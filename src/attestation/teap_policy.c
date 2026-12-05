#include "teap_experimental.h"

#include <string.h>

enum { VENDOR_TLV = 7, MANDATORY = 0x80, DOCUMENTATION_PEN = 32473 };

static bool valid_pen(uint32_t enterprise)
{
    return enterprise && enterprise <= 0xffffff && enterprise != DOCUMENTATION_PEN;
}

static void header(uint8_t *wire, uint32_t enterprise, size_t payload_length)
{
    size_t length = payload_length + 4;
    wire[0] = MANDATORY;
    wire[1] = VENDOR_TLV;
    wire[2] = (uint8_t)(length >> 8);
    wire[3] = (uint8_t)length;
    wire[4] = 0;
    wire[5] = (uint8_t)(enterprise >> 16);
    wire[6] = (uint8_t)(enterprise >> 8);
    wire[7] = (uint8_t)enterprise;
}

static bool valid_header(const uint8_t *wire, size_t length, uint32_t enterprise)
{
    return valid_pen(enterprise) && length >= TEAP_EVIDENCE_HEADER &&
           length <= TEAP_EVIDENCE_REQUEST &&
           wire[0] == MANDATORY && wire[1] == VENDOR_TLV &&
           ((size_t)wire[2] << 8 | wire[3]) == length - 4 &&
           wire[4] == 0 && ((uint32_t)wire[5] << 16 | (uint32_t)wire[6] << 8 | wire[7]) == enterprise;
}

static int fail(TeapEvidencePolicy *policy)
{
    policy->state = TEAP_EVIDENCE_FAILED;
    policy->challenge = (EvidenceChallenge){0};
    return -1;
}

static int begin(TeapEvidencePolicy *policy, bool inner_authenticated, bool binding_verified,
                 const uint8_t device[EVIDENCE_ID], const uint8_t session[EVIDENCE_SESSION],
                 uint64_t now, uint64_t expires, uint8_t *request)
{
    if (policy->state != TEAP_EVIDENCE_NEW || !inner_authenticated || !binding_verified ||
        evidence_issue(&policy->challenge, device, session, now, expires) ||
        evidence_exchange_request(&policy->challenge, request))
        return fail(policy);
    policy->state = TEAP_EVIDENCE_WAITING;
    return 0;
}

static int verify(TeapEvidencePolicy *policy, const uint8_t *payload, size_t length,
                  const uint8_t reference[EVIDENCE_DIGEST], EVP_PKEY *public_key, uint64_t now)
{
    if (policy->state != TEAP_EVIDENCE_WAITING ||
        evidence_exchange_accept(&policy->challenge, payload, length, reference, public_key, now))
        return fail(policy);
    policy->state = TEAP_EVIDENCE_PASSED;
    return 0;
}

int teap_evidence_begin(TeapEvidencePolicy *policy, uint32_t enterprise,
                       bool inner_authenticated, bool binding_verified,
                       const uint8_t device[EVIDENCE_ID],
                       const uint8_t session[EVIDENCE_SESSION], uint64_t now, uint64_t expires,
                       uint8_t request[TEAP_EVIDENCE_REQUEST])
{
    if (!valid_pen(enterprise))
        return fail(policy);
    if (begin(policy, inner_authenticated, binding_verified, device, session, now, expires,
              request + TEAP_EVIDENCE_HEADER))
        return -1;
    header(request, enterprise, EVIDENCE_REQUEST_WIRE);
    policy->enterprise = enterprise;
    return 0;
}

int teap_evidence_reply(uint32_t enterprise, bool inner_authenticated, bool binding_verified,
                       const uint8_t *request, size_t request_length,
                       const uint8_t device[EVIDENCE_ID], const uint8_t session[EVIDENCE_SESSION],
                       const uint8_t measurement[EVIDENCE_DIGEST], EVP_PKEY *signer,
                       uint8_t reply[TEAP_EVIDENCE_REPLY_MAX], size_t *reply_length)
{
    *reply_length = 0;
    size_t payload_length;
    if (!inner_authenticated || !binding_verified ||
        !valid_header(request, request_length, enterprise) ||
        evidence_exchange_reply(request + TEAP_EVIDENCE_HEADER, request_length - TEAP_EVIDENCE_HEADER,
                                device, session, measurement, signer,
                                reply + TEAP_EVIDENCE_HEADER, &payload_length))
        return -1;
    header(reply, enterprise, payload_length);
    *reply_length = TEAP_EVIDENCE_HEADER + payload_length;
    return 0;
}

int teap_evidence_verify(TeapEvidencePolicy *policy, const uint8_t *response, size_t length,
                        const uint8_t reference[EVIDENCE_DIGEST], EVP_PKEY *public_key, uint64_t now)
{
    if (!valid_header(response, length, policy->enterprise))
        return fail(policy);
    return verify(policy, response + TEAP_EVIDENCE_HEADER, length - TEAP_EVIDENCE_HEADER,
                  reference, public_key, now);
}

bool teap_evidence_allows_result(TeapEvidencePolicy *policy, uint64_t now)
{
    if ((policy->state == TEAP_EVIDENCE_WAITING || policy->state == TEAP_EVIDENCE_PASSED) &&
        now >= policy->challenge.expires)
        fail(policy);
    return policy->state == TEAP_EVIDENCE_PASSED;
}

enum { EAP_PAYLOAD = 9, EAP_REQUEST = 1, EAP_RESPONSE = 2, EAP_EXPERIMENTAL = 255,
       EAP_IDENTIFIER_OFFSET = 5, EAP_TYPE_DATA_OFFSET = 9 };
static const uint8_t experiment[] = {'R', 'L', 'A', 'B'};

static void experimental_header(uint8_t *wire, uint8_t code, uint8_t identifier, size_t payload)
{
    size_t eap_length = payload + TEAP_EXPERIMENTAL_HEADER - 4;
    wire[0] = MANDATORY;
    wire[1] = EAP_PAYLOAD;
    wire[2] = (uint8_t)(eap_length >> 8);
    wire[3] = (uint8_t)eap_length;
    wire[4] = code;
    wire[EAP_IDENTIFIER_OFFSET] = identifier;
    wire[6] = wire[2];
    wire[7] = wire[3];
    wire[8] = EAP_EXPERIMENTAL;
    memcpy(wire + EAP_TYPE_DATA_OFFSET, experiment, sizeof(experiment));
}

static bool experimental_header_valid(const uint8_t *wire, size_t length, uint8_t code)
{
    return length >= TEAP_EXPERIMENTAL_HEADER && length <= TEAP_EXPERIMENTAL_REQUEST &&
           wire[0] == MANDATORY && wire[1] == EAP_PAYLOAD &&
           ((size_t)wire[2] << 8 | wire[3]) == length - 4 &&
           wire[4] == code && wire[6] == wire[2] && wire[7] == wire[3] &&
           wire[8] == EAP_EXPERIMENTAL &&
           !memcmp(wire + EAP_TYPE_DATA_OFFSET, experiment, sizeof(experiment));
}

int teap_experimental_begin(TeapEvidencePolicy *policy, uint8_t identifier,
                            bool inner_authenticated, bool binding_verified,
                            const uint8_t device[EVIDENCE_ID], const uint8_t session[EVIDENCE_SESSION],
                            uint64_t now, uint64_t expires, uint8_t request[TEAP_EXPERIMENTAL_REQUEST])
{
    if (begin(policy, inner_authenticated, binding_verified, device, session, now, expires,
              request + TEAP_EXPERIMENTAL_HEADER))
        return -1;
    policy->experimental_identifier = identifier;
    experimental_header(request, EAP_REQUEST, identifier, EVIDENCE_REQUEST_WIRE);
    return 0;
}

int teap_experimental_reply(bool inner_authenticated, bool binding_verified,
                            const uint8_t *request, size_t request_length,
                            const uint8_t device[EVIDENCE_ID], const uint8_t session[EVIDENCE_SESSION],
                            const uint8_t measurement[EVIDENCE_DIGEST], EVP_PKEY *signer,
                            uint8_t reply[TEAP_EXPERIMENTAL_REPLY_MAX], size_t *reply_length)
{
    *reply_length = 0;
    size_t payload;
    if (!inner_authenticated || !binding_verified ||
        !experimental_header_valid(request, request_length, EAP_REQUEST) ||
        evidence_exchange_reply(request + TEAP_EXPERIMENTAL_HEADER,
                                request_length - TEAP_EXPERIMENTAL_HEADER, device, session,
                                measurement, signer, reply + TEAP_EXPERIMENTAL_HEADER, &payload))
        return -1;
    experimental_header(reply, EAP_RESPONSE, request[EAP_IDENTIFIER_OFFSET], payload);
    *reply_length = TEAP_EXPERIMENTAL_HEADER + payload;
    return 0;
}

int teap_experimental_verify(TeapEvidencePolicy *policy, const uint8_t *reply, size_t length,
                             const uint8_t reference[EVIDENCE_DIGEST], EVP_PKEY *public_key,
                             uint64_t now)
{
    if (policy->enterprise || !experimental_header_valid(reply, length, EAP_RESPONSE) ||
        reply[EAP_IDENTIFIER_OFFSET] != policy->experimental_identifier)
        return fail(policy);
    return verify(policy, reply + TEAP_EXPERIMENTAL_HEADER, length - TEAP_EXPERIMENTAL_HEADER,
                  reference, public_key, now);
}
