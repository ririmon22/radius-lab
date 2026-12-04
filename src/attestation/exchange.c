#include "exchange.h"

#include <string.h>

enum { RECORD_VERSION = 1, CHALLENGE = 1, RESPONSE = 2 };
enum { DEVICE_OFFSET = 2, SESSION_OFFSET = DEVICE_OFFSET + EVIDENCE_ID,
       NONCE_OFFSET = SESSION_OFFSET + EVIDENCE_SESSION };
enum { MEASUREMENT_OFFSET = 2, LENGTH_OFFSET = MEASUREMENT_OFFSET + EVIDENCE_DIGEST,
       SIGNATURE_OFFSET = LENGTH_OFFSET + 1 };

int evidence_exchange_request(const EvidenceChallenge *challenge,
                              uint8_t wire[EVIDENCE_REQUEST_WIRE])
{
    if (!challenge->pending)
        return -1;
    wire[0] = RECORD_VERSION;
    wire[1] = CHALLENGE;
    memcpy(wire + DEVICE_OFFSET, challenge->device, EVIDENCE_ID);
    memcpy(wire + SESSION_OFFSET, challenge->session, EVIDENCE_SESSION);
    memcpy(wire + NONCE_OFFSET, challenge->nonce, EVIDENCE_NONCE);
    return 0;
}

int evidence_exchange_reply(const uint8_t *wire, size_t length,
                            const uint8_t device[EVIDENCE_ID],
                            const uint8_t session[EVIDENCE_SESSION],
                            const uint8_t measurement[EVIDENCE_DIGEST],
                            EVP_PKEY *signer, uint8_t reply[EVIDENCE_REPLY_WIRE_MAX],
                            size_t *reply_length)
{
    *reply_length = 0;
    if (length != EVIDENCE_REQUEST_WIRE ||
        wire[0] != RECORD_VERSION || wire[1] != CHALLENGE ||
        memcmp(wire + DEVICE_OFFSET, device, EVIDENCE_ID) ||
        memcmp(wire + SESSION_OFFSET, session, EVIDENCE_SESSION))
        return -1;

    EvidenceChallenge challenge = {0};
    memcpy(challenge.device, device, EVIDENCE_ID);
    memcpy(challenge.session, session, EVIDENCE_SESSION);
    memcpy(challenge.nonce, wire + NONCE_OFFSET, EVIDENCE_NONCE);
    size_t signature_length = EVIDENCE_SIGNATURE_MAX;
    if (evidence_sign(&challenge, measurement, signer, reply + SIGNATURE_OFFSET,
                      &signature_length) || !signature_length ||
        signature_length > EVIDENCE_SIGNATURE_MAX)
        return -1;

    reply[0] = RECORD_VERSION;
    reply[1] = RESPONSE;
    memcpy(reply + MEASUREMENT_OFFSET, measurement, EVIDENCE_DIGEST);
    reply[LENGTH_OFFSET] = (uint8_t)signature_length;
    *reply_length = SIGNATURE_OFFSET + signature_length;
    return 0;
}

int evidence_exchange_accept(EvidenceChallenge *challenge, const uint8_t *wire,
                             size_t length, const uint8_t reference[EVIDENCE_DIGEST],
                             EVP_PKEY *expected_key, uint64_t now)
{
    if (length <= SIGNATURE_OFFSET || length > EVIDENCE_REPLY_WIRE_MAX ||
        wire[0] != RECORD_VERSION || wire[1] != RESPONSE ||
        wire[LENGTH_OFFSET] != length - SIGNATURE_OFFSET) {
        challenge->pending = false;
        return -1;
    }

    return evidence_accept(challenge, wire + MEASUREMENT_OFFSET, reference,
                           expected_key, wire + SIGNATURE_OFFSET,
                           wire[LENGTH_OFFSET], now);
}
