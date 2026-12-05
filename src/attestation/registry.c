#include "registry.h"

#include <string.h>
#include <openssl/pem.h>
#include <openssl/core_names.h>

static const EvidenceRegistration *find_certificate(
    X509 *cert, const EvidenceRegistration *entries, size_t count)
{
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

const EvidenceRegistration *evidence_registry_select(
    SSL *server, const EvidenceRegistration *entries, size_t count)
{
    if (!server || !entries || !count || !SSL_is_server(server) || !SSL_is_init_finished(server) ||
        SSL_version(server) != TLS1_3_VERSION || SSL_session_reused(server) ||
        (SSL_get_verify_mode(server) & (SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT)) !=
            (SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT) ||
        SSL_get_verify_result(server) != X509_V_OK)
        return NULL;

    return find_certificate(SSL_get0_peer_certificate(server), entries, count);
}

const EvidenceRegistration *evidence_registry_local(SSL *tls, const EvidenceRegistry *registry)
{
    if (!tls || SSL_is_server(tls) || !SSL_is_init_finished(tls) ||
        SSL_version(tls) != TLS1_3_VERSION || SSL_session_reused(tls))
        return NULL;
    return find_certificate(SSL_get_certificate(tls), registry->entries, registry->count);
}

void evidence_registry_clear(EvidenceRegistry *registry)
{
    for (size_t i = 0; i < registry->count; ++i)
        EVP_PKEY_free(registry->entries[i].verification_key);
    *registry = (EvidenceRegistry){0};
}

static int digit(char ch)
{
    if (ch >= '0' && ch <= '9')
        return ch - '0';
    if (ch >= 'a' && ch <= 'f')
        return ch - 'a' + 10;
    return -1;
}

static bool decode(const char *hex, uint8_t *bytes, size_t length)
{
    if (strlen(hex) != length * 2)
        return false;
    for (size_t i = 0; i < length; ++i) {
        int high = digit(hex[2 * i]), low = digit(hex[2 * i + 1]);
        if (high < 0 || low < 0)
            return false;
        bytes[i] = (uint8_t)(high * 16 + low);
    }
    return true;
}

static int reject_password(char *buffer, int length, int writing, void *context)
{
    (void)buffer;
    (void)length;
    (void)writing;
    (void)context;
    return 0;
}

int evidence_registry_load(EvidenceRegistry *registry, const char *path, bool signing)
{
    FILE *config = fopen(path, "r");
    if (!config)
        return -1;
    char line[1024];
    int result = -1;
    while (fgets(line, sizeof(line), config)) {
        char fingerprint[65], device[33], reference[65], key_path[768], extra;
        if (!strchr(line, '\n') || registry->count == EVIDENCE_REGISTRY_MAX ||
            sscanf(line, "%64s %32s %64s %767s %c", fingerprint, device, reference,
                   key_path, &extra) != 4 || key_path[0] != '/')
            goto done;
        EvidenceRegistration *entry = &registry->entries[registry->count];
        if (!decode(fingerprint, entry->certificate_sha256, EVIDENCE_DIGEST) ||
            !decode(device, entry->device, EVIDENCE_ID) ||
            !decode(reference, entry->reference, EVIDENCE_DIGEST))
            goto done;
        for (size_t i = 0; i < registry->count; ++i) {
            if (!memcmp(entry->certificate_sha256, registry->entries[i].certificate_sha256,
                        EVIDENCE_DIGEST) || !memcmp(entry->device, registry->entries[i].device, EVIDENCE_ID))
                goto done;
        }
        FILE *key = fopen(key_path, "r");
        if (!key)
            goto done;
        entry->verification_key = signing ? PEM_read_PrivateKey(key, NULL, reject_password, NULL) :
                                            PEM_read_PUBKEY(key, NULL, reject_password, NULL);
        fclose(key);
        ++registry->count;
        char group[32];
        if (!entry->verification_key || !EVP_PKEY_is_a(entry->verification_key, "EC") ||
            !EVP_PKEY_get_utf8_string_param(entry->verification_key, OSSL_PKEY_PARAM_GROUP_NAME,
                                            group, sizeof(group), NULL) ||
            strcmp(group, "prime256v1"))
            goto done;
    }
    if (registry->count && !ferror(config))
        result = 0;
done:
    fclose(config);
    if (result)
        evidence_registry_clear(registry);
    return result;
}
