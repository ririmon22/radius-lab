#ifndef RLAB_TEAP_EXPERIMENTAL_H
#define RLAB_TEAP_EXPERIMENTAL_H

#include "teap_policy.h"

/* The experimental carrier uses the same evaluation state as the PEN API. */
enum { TEAP_EXPERIMENTAL_HEADER = 13,
       TEAP_EXPERIMENTAL_REQUEST = TEAP_EXPERIMENTAL_HEADER + EVIDENCE_REQUEST_WIRE,
       TEAP_EXPERIMENTAL_REPLY_MAX = TEAP_EXPERIMENTAL_HEADER + EVIDENCE_REPLY_WIRE_MAX };

int teap_experimental_begin(TeapEvidencePolicy *policy, uint8_t identifier,
                            bool inner_authenticated, bool binding_verified,
                            const uint8_t device[EVIDENCE_ID], const uint8_t session[EVIDENCE_SESSION],
                            uint64_t now, uint64_t expires,
                            uint8_t request[TEAP_EXPERIMENTAL_REQUEST]);
int teap_experimental_reply(bool inner_authenticated, bool binding_verified,
                            const uint8_t *request, size_t request_length,
                            const uint8_t device[EVIDENCE_ID], const uint8_t session[EVIDENCE_SESSION],
                            const uint8_t measurement[EVIDENCE_DIGEST], EVP_PKEY *signer,
                            uint8_t reply[TEAP_EXPERIMENTAL_REPLY_MAX], size_t *reply_length);
int teap_experimental_verify(TeapEvidencePolicy *policy, const uint8_t *reply, size_t length,
                             const uint8_t reference[EVIDENCE_DIGEST], EVP_PKEY *public_key,
                             uint64_t now);

#endif
