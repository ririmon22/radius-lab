#ifndef RLAB_EVIDENCE_REGISTRY_H
#define RLAB_EVIDENCE_REGISTRY_H

#include "evidence.h"
#include <openssl/ssl.h>

typedef struct {
    uint8_t certificate_sha256[EVIDENCE_DIGEST];
    uint8_t device[EVIDENCE_ID];
    uint8_t reference[EVIDENCE_DIGEST];
    EVP_PKEY *verification_key;
} EvidenceRegistration;

/* Returns a borrowed entry selected by the authenticated outer TLS certificate.
 * The caller owns the registry and must keep it immutable for the session. */
const EvidenceRegistration *evidence_registry_select(
    SSL *server, const EvidenceRegistration *entries, size_t count);

#endif
