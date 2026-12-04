#include "evidence.h"
#include <openssl/core_names.h>
#include <openssl/rand.h>
#include <string.h>

int evidence_issue(EvidenceChallenge *challenge, const uint8_t device[EVIDENCE_ID],
                   const uint8_t session[EVIDENCE_SESSION], uint64_t now, uint64_t expires)
{
    *challenge = (EvidenceChallenge){0};
    if (expires <= now || RAND_bytes(challenge->nonce, EVIDENCE_NONCE) != 1) return -1;
    memcpy(challenge->device, device, EVIDENCE_ID);
    memcpy(challenge->session, session, EVIDENCE_SESSION);
    challenge->expires = expires;
    challenge->pending = true;
    return 0;
}

static bool p256(EVP_PKEY *key)
{
    char name[32];
    return key && EVP_PKEY_is_a(key, "EC") &&
        EVP_PKEY_get_utf8_string_param(key, OSSL_PKEY_PARAM_GROUP_NAME, name, sizeof(name), NULL) &&
        !strcmp(name, "prime256v1");
}

static size_t encode(const EvidenceChallenge *challenge, const uint8_t measurement[EVIDENCE_DIGEST],
                     uint8_t *out)
{
    static const uint8_t domain[] = "radius-lab/mock-evidence/v1";
    uint8_t *ptr = out;
    memcpy(ptr, domain, sizeof(domain)); ptr += sizeof(domain);
    memcpy(ptr, challenge->device, EVIDENCE_ID); ptr += EVIDENCE_ID;
    memcpy(ptr, challenge->session, EVIDENCE_SESSION); ptr += EVIDENCE_SESSION;
    memcpy(ptr, challenge->nonce, EVIDENCE_NONCE); ptr += EVIDENCE_NONCE;
    memcpy(ptr, measurement, EVIDENCE_DIGEST); ptr += EVIDENCE_DIGEST;
    return (size_t)(ptr - out);
}

int evidence_sign(const EvidenceChallenge *challenge, const uint8_t measurement[EVIDENCE_DIGEST],
                  EVP_PKEY *key, uint8_t *signature, size_t *length)
{
    if (!p256(key)) return -1;
    uint8_t data[192];
    size_t len = encode(challenge, measurement, data);
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    int ok = ctx && EVP_DigestSignInit(ctx, NULL, EVP_sha256(), NULL, key) == 1 &&
             EVP_DigestSign(ctx, signature, length, data, len) == 1;
    EVP_MD_CTX_free(ctx);
    return ok ? 0 : -1;
}

int evidence_accept(EvidenceChallenge *challenge, const uint8_t measurement[EVIDENCE_DIGEST],
                    const uint8_t reference[EVIDENCE_DIGEST], EVP_PKEY *expected_key,
                    const uint8_t *signature, size_t length, uint64_t now)
{
    bool live = challenge->pending && now < challenge->expires;
    challenge->pending = false;
    if (!live || !p256(expected_key) || !signature || length == 0 || length > 72 ||
        CRYPTO_memcmp(measurement, reference, EVIDENCE_DIGEST))
        return -1;
    uint8_t data[192];
    size_t len = encode(challenge, measurement, data);
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    int ok = ctx && EVP_DigestVerifyInit(ctx, NULL, EVP_sha256(), NULL, expected_key) == 1 &&
             EVP_DigestVerify(ctx, signature, length, data, len) == 1;
    EVP_MD_CTX_free(ctx);
    return ok ? 0 : -1;
}
