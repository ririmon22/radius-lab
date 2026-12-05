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

enum { EVIDENCE_REGISTRY_MAX = 32 };
typedef struct {
    EvidenceRegistration entries[EVIDENCE_REGISTRY_MAX];
    size_t count;
} EvidenceRegistry;

int evidence_registry_load(EvidenceRegistry *registry, const char *path, bool signing);
void evidence_registry_clear(EvidenceRegistry *registry);
const EvidenceRegistration *evidence_registry_local(SSL *tls, const EvidenceRegistry *registry);

#endif
