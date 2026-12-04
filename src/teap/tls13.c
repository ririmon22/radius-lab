#include "tls13.h"
#include <openssl/core_names.h>
#include <openssl/params.h>
#include <string.h>

enum { TEAP_TYPE = 0x37, TEAP_IMSK = 32, TEAP_MAC_OFFSET = 40 };
static const uint8_t type = TEAP_TYPE;

static const EVP_MD *handshake_digest(SSL *tls)
{
    if (!tls || !SSL_is_init_finished(tls) || SSL_version(tls) != TLS1_3_VERSION ||
        SSL_session_reused(tls))
        return NULL;
    const SSL_CIPHER *cipher = SSL_get_current_cipher(tls);
    return cipher ? SSL_CIPHER_get_handshake_digest(cipher) : NULL;
}

static int derive(SSL *tls, const char *label, const uint8_t *context,
                  size_t context_len, uint8_t *out, size_t size)
{
    if (handshake_digest(tls) &&
        SSL_export_keying_material(tls, out, size, label, strlen(label),
                                   context, context_len, 1) == 1)
        return 0;
    OPENSSL_cleanse(out, size);
    return -1;
}

int teap13_seed(SSL *tls, uint8_t out[TEAP_SEED])
{
    return derive(tls, "EXPORTER: teap session key seed", &type, 1, out, TEAP_SEED);
}

int teap13_id(SSL *tls, uint8_t out[TEAP_ID])
{
    out[0] = 0;
    if (derive(tls, "EXPORTER_EAP_TLS_Method-Id", &type, 1, out + 1, TEAP_ID - 1))
        return -1;
    out[0] = type;
    return 0;
}

int teap13_chain(SSL *tls, const uint8_t prior[TEAP_SEED], const uint8_t *inner,
                 size_t inner_len, uint8_t next[TEAP_SEED], uint8_t cmk[TEAP_CMK])
{
    uint8_t context[TEAP_SEED + TEAP_IMSK] = {0}, material[TEAP_SEED + TEAP_CMK] = {0};
    memcpy(context, prior, TEAP_SEED);
    int result = -1;
    if ((!inner && inner_len) || (inner && !inner_len)) goto done;
    if (inner && derive(tls, "TEAPbindkey@ietf.org", inner, inner_len,
                        context + TEAP_SEED, TEAP_IMSK)) goto done;
    if (derive(tls, "EXPORTER: Inner Methods Compound Keys", context, sizeof(context),
               material, sizeof(material))) goto done;
    memcpy(next, material, TEAP_SEED);
    memcpy(cmk, material + TEAP_SEED, TEAP_CMK);
    result = 0;
done:
    if (result) {
        OPENSSL_cleanse(next, TEAP_SEED);
        OPENSSL_cleanse(cmk, TEAP_CMK);
    }
    OPENSSL_cleanse(material, sizeof(material));
    OPENSSL_cleanse(context, sizeof(context));
    return result;
}

int teap13_keys(SSL *tls, const uint8_t seed[TEAP_SEED], uint8_t msk[TEAP_KEY],
                uint8_t emsk[TEAP_KEY])
{
    if (!derive(tls, "EXPORTER: Session Key Generating Function", seed, TEAP_SEED, msk, TEAP_KEY) &&
        !derive(tls, "EXPORTER: Extended Session Key Generating Function", seed, TEAP_SEED, emsk, TEAP_KEY))
        return 0;
    OPENSSL_cleanse(msk, TEAP_KEY);
    OPENSSL_cleanse(emsk, TEAP_KEY);
    return -1;
}

int teap13_mac(SSL *tls, const uint8_t cmk[TEAP_CMK], const uint8_t binding[TEAP_BINDING],
               const uint8_t *server_outer, size_t server_len,
               const uint8_t *peer_outer, size_t peer_len, uint8_t out[TEAP_CMK])
{
    const EVP_MD *md = handshake_digest(tls);
    uint8_t buffer[TEAP_BINDING + 1] = {0}, full[EVP_MAX_MD_SIZE] = {0};
    size_t len = 0;
    EVP_MAC *mac = NULL;
    EVP_MAC_CTX *ctx = NULL;
    int result = -1;
    if (!md || (server_len && !server_outer) || (peer_len && !peer_outer)) goto done;
    const char *name = EVP_MD_get0_name(md);
    OSSL_PARAM params[] = {OSSL_PARAM_construct_utf8_string(OSSL_MAC_PARAM_DIGEST,
                                                           (char *)name, 0),
                           OSSL_PARAM_construct_end()};
    memcpy(buffer, binding, TEAP_MAC_OFFSET);
    buffer[TEAP_BINDING] = type;
    mac = EVP_MAC_fetch(NULL, "HMAC", NULL);
    if (!mac) goto done;
    ctx = EVP_MAC_CTX_new(mac);
    if (!ctx || EVP_MAC_init(ctx, cmk, TEAP_CMK, params) != 1 ||
        EVP_MAC_update(ctx, buffer, sizeof(buffer)) != 1 ||
        (server_len && EVP_MAC_update(ctx, server_outer, server_len) != 1) ||
        (peer_len && EVP_MAC_update(ctx, peer_outer, peer_len) != 1) ||
        EVP_MAC_final(ctx, full, &len, sizeof(full)) != 1 || len < TEAP_CMK) goto done;
    memcpy(out, full, TEAP_CMK);
    result = 0;
done:
    if (result) OPENSSL_cleanse(out, TEAP_CMK);
    OPENSSL_cleanse(full, sizeof(full));
    EVP_MAC_CTX_free(ctx);
    EVP_MAC_free(mac);
    return result;
}

int teap13_verify(SSL *tls, const uint8_t cmk[TEAP_CMK], const uint8_t binding[TEAP_BINDING],
                  const uint8_t *server_outer, size_t server_len,
                  const uint8_t *peer_outer, size_t peer_len, const uint8_t expected[TEAP_CMK])
{
    uint8_t mac[TEAP_CMK];
    int result = teap13_mac(tls, cmk, binding, server_outer, server_len, peer_outer, peer_len, mac);
    if (!result && CRYPTO_memcmp(mac, expected, sizeof(mac))) result = -1;
    OPENSSL_cleanse(mac, sizeof(mac));
    return result;
}
