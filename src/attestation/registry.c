#include "registry.h"

#include <string.h>

const EvidenceRegistration *evidence_registry_select(
    SSL *server, const EvidenceRegistration *entries, size_t count)
{
    if (!server || !entries || !count || !SSL_is_server(server) || !SSL_is_init_finished(server) ||
        SSL_version(server) != TLS1_3_VERSION || SSL_session_reused(server) ||
        (SSL_get_verify_mode(server) & (SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT)) !=
            (SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT) ||
        SSL_get_verify_result(server) != X509_V_OK)
        return NULL;

    X509 *cert = SSL_get0_peer_certificate(server);
    uint8_t fingerprint[EVIDENCE_DIGEST];
    unsigned int length = 0;
    if (!cert || X509_digest(cert, EVP_sha256(), fingerprint, &length) != 1 ||
        length != sizeof(fingerprint))
        return NULL;

    const EvidenceRegistration *match = NULL;
    for (size_t i = 0; i < count; ++i) {
        if (memcmp(entries[i].certificate_sha256, fingerprint, sizeof(fingerprint)))
            continue;
        if (match || !entries[i].verification_key)
            return NULL;
        match = &entries[i];
    }
    return match;
}
