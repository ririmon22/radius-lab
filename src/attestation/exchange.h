#ifndef RLAB_EVIDENCE_EXCHANGE_H
#define RLAB_EVIDENCE_EXCHANGE_H

#include "evidence.h"

enum {
    EVIDENCE_REQUEST_WIRE = 2 + EVIDENCE_ID + EVIDENCE_SESSION + EVIDENCE_NONCE,
    EVIDENCE_SIGNATURE_MAX = 72,
    EVIDENCE_REPLY_WIRE_MAX = 2 + EVIDENCE_DIGEST + 1 + EVIDENCE_SIGNATURE_MAX
};

/* These records are carried inside an authenticated TEAP tunnel. Both roles
 * supply the session identifier independently derived from their live tunnel. */
int evidence_exchange_request(const EvidenceChallenge *challenge,
                              uint8_t wire[EVIDENCE_REQUEST_WIRE]);
int evidence_exchange_reply(const uint8_t *wire, size_t length,
                            const uint8_t device[EVIDENCE_ID],
                            const uint8_t session[EVIDENCE_SESSION],
                            const uint8_t measurement[EVIDENCE_DIGEST],
                            EVP_PKEY *signer, uint8_t reply[EVIDENCE_REPLY_WIRE_MAX],
                            size_t *reply_length);
int evidence_exchange_accept(EvidenceChallenge *challenge, const uint8_t *wire,
                             size_t length, const uint8_t reference[EVIDENCE_DIGEST],
                             EVP_PKEY *expected_key, uint64_t now);

#endif
