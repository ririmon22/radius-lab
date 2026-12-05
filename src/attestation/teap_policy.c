#include "teap_policy.h"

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

int teap_evidence_begin(TeapEvidencePolicy *policy, uint32_t enterprise,
                       bool inner_authenticated, bool binding_verified,
                       const uint8_t device[EVIDENCE_ID],
                       const uint8_t session[EVIDENCE_SESSION], uint64_t now, uint64_t expires,
                       uint8_t request[TEAP_EVIDENCE_REQUEST])
{
    if (policy->state != TEAP_EVIDENCE_NEW || !inner_authenticated || !binding_verified ||
        !valid_pen(enterprise) ||
        evidence_issue(&policy->challenge, device, session, now, expires) ||
        evidence_exchange_request(&policy->challenge, request + TEAP_EVIDENCE_HEADER))
        return fail(policy);
    header(request, enterprise, EVIDENCE_REQUEST_WIRE);
    policy->enterprise = enterprise;
    policy->state = TEAP_EVIDENCE_WAITING;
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
    if (policy->state != TEAP_EVIDENCE_WAITING ||
        !valid_header(response, length, policy->enterprise) ||
        evidence_exchange_accept(&policy->challenge, response + TEAP_EVIDENCE_HEADER,
                                 length - TEAP_EVIDENCE_HEADER, reference, public_key, now))
        return fail(policy);
    policy->state = TEAP_EVIDENCE_PASSED;
    return 0;
}

bool teap_evidence_allows_result(TeapEvidencePolicy *policy, uint64_t now)
{
    if ((policy->state == TEAP_EVIDENCE_WAITING || policy->state == TEAP_EVIDENCE_PASSED) &&
        now >= policy->challenge.expires)
        fail(policy);
    return policy->state == TEAP_EVIDENCE_PASSED;
}
