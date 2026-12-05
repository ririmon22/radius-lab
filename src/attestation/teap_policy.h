#ifndef RLAB_TEAP_POLICY_H
#define RLAB_TEAP_POLICY_H

#include "exchange.h"

enum { TEAP_EVIDENCE_HEADER = 8, TEAP_EVIDENCE_REQUEST = TEAP_EVIDENCE_HEADER + EVIDENCE_REQUEST_WIRE,
       TEAP_EVIDENCE_REPLY_MAX = TEAP_EVIDENCE_HEADER + EVIDENCE_REPLY_WIRE_MAX };

typedef enum {
    TEAP_EVIDENCE_NEW,
    TEAP_EVIDENCE_WAITING,
    TEAP_EVIDENCE_PASSED,
    TEAP_EVIDENCE_FAILED
} TeapEvidenceState;

typedef struct {
    TeapEvidenceState state;
    EvidenceChallenge challenge;
    uint32_t enterprise;
    uint8_t experimental_identifier;
} TeapEvidencePolicy;

/* One zero-initialized policy per TLS session. The caller supplies the
 * registered identity and PEN, the local TEAP Session-Id, and monotonic time. */
int teap_evidence_begin(TeapEvidencePolicy *policy, uint32_t enterprise,
                       bool inner_authenticated, bool binding_verified,
                       const uint8_t device[EVIDENCE_ID],
                       const uint8_t session[EVIDENCE_SESSION], uint64_t now, uint64_t expires,
                       uint8_t request[TEAP_EVIDENCE_REQUEST]);
int teap_evidence_reply(uint32_t enterprise, bool inner_authenticated, bool binding_verified,
                       const uint8_t *request, size_t request_length,
                       const uint8_t device[EVIDENCE_ID], const uint8_t session[EVIDENCE_SESSION],
                       const uint8_t measurement[EVIDENCE_DIGEST], EVP_PKEY *signer,
                       uint8_t reply[TEAP_EVIDENCE_REPLY_MAX], size_t *reply_length);
int teap_evidence_verify(TeapEvidencePolicy *policy, const uint8_t *response, size_t length,
                        const uint8_t reference[EVIDENCE_DIGEST], EVP_PKEY *public_key, uint64_t now);
bool teap_evidence_allows_result(TeapEvidencePolicy *policy, uint64_t now);

#endif
