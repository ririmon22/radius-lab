#ifndef RLAB_EVIDENCE_H
#define RLAB_EVIDENCE_H
#include <openssl/evp.h>
#include <stdbool.h>
#include <stdint.h>

enum { EVIDENCE_ID = 16, EVIDENCE_SESSION = 65, EVIDENCE_DIGEST = 32, EVIDENCE_NONCE = 32 };
typedef struct {
    uint8_t device[EVIDENCE_ID], session[EVIDENCE_SESSION], nonce[EVIDENCE_NONCE];
    uint64_t expires;
    bool pending;
} EvidenceChallenge;

int evidence_issue(EvidenceChallenge *challenge, const uint8_t device[EVIDENCE_ID],
                   const uint8_t session[EVIDENCE_SESSION], uint64_t now, uint64_t expires);
int evidence_sign(const EvidenceChallenge *challenge, const uint8_t measurement[EVIDENCE_DIGEST],
                  EVP_PKEY *key, uint8_t *signature, size_t *length);
/* expected_key and reference are selected from the local trust registry. */
int evidence_accept(EvidenceChallenge *challenge, const uint8_t measurement[EVIDENCE_DIGEST],
                    const uint8_t reference[EVIDENCE_DIGEST], EVP_PKEY *expected_key,
                    const uint8_t *signature, size_t length, uint64_t now);
#endif
