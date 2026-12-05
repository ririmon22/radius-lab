#include "tls13.h"
#include "teap_experimental.h"
#include "registry.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static SSL_CTX *context(int server)
{
    SSL_CTX *ctx = SSL_CTX_new(server ? TLS_server_method() : TLS_client_method());
    assert(ctx);
    assert(SSL_CTX_set_min_proto_version(ctx, TLS1_3_VERSION));
    assert(SSL_CTX_set_max_proto_version(ctx, TLS1_3_VERSION));
    assert(SSL_CTX_set_ciphersuites(ctx, "TLS_AES_128_GCM_SHA256"));
    assert(SSL_CTX_set_num_tickets(ctx, 0));
    SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER | (server ? SSL_VERIFY_FAIL_IF_NO_PEER_CERT : 0), NULL);
    return ctx;
}

static void handshake(SSL *client, SSL *server)
{
    BIO *a, *b;
    assert(BIO_new_bio_pair(&a, 0, &b, 0));
    SSL_set_bio(client, a, a);
    SSL_set_bio(server, b, b);
    SSL_set_connect_state(client);
    SSL_set_accept_state(server);
    SSL *ends[] = {client, server};
    for (unsigned i = 0; i < 32; ++i) {
        for (unsigned j = 0; j < 2; ++j) {
            if (SSL_is_init_finished(ends[j])) continue;
            int rc = SSL_do_handshake(ends[j]);
            if (rc != 1) {
                int error = SSL_get_error(ends[j], rc);
                assert(error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE);
            }
        }
        if (SSL_is_init_finished(client) && SSL_is_init_finished(server)) return;
    }
    assert(!"TLS handshake did not complete");
}

static void reference_export(SSL *tls, const char *label, const uint8_t *context,
                             size_t len, uint8_t *out, size_t size)
{
    assert(SSL_export_keying_material(tls, out, size, label, strlen(label), context, len, 1));
}

static void mock_evidence_tunnel(SSL *client, SSL *server, const uint8_t ids[2][TEAP_ID])
{
    uint8_t device[EVIDENCE_ID] = {1};
    uint8_t reference[EVIDENCE_DIGEST] = {2}, bad_measurement[EVIDENCE_DIGEST] = {3};
    uint8_t challenge_record[TEAP_EVIDENCE_REQUEST], reply[TEAP_EVIDENCE_REPLY_MAX];
    uint8_t received[TEAP_EVIDENCE_REQUEST];
    _Static_assert((int) EVIDENCE_SESSION == (int) TEAP_ID, "TEAP session identifier length");
    _Static_assert(sizeof(received) >= sizeof(reply), "test receive buffer");
    EVP_PKEY *signer = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "prime256v1");
    assert(signer);
    unsigned char *der = NULL;
    int der_length = i2d_PUBKEY(signer, &der);
    assert(der_length > 0);
    const unsigned char *cursor = der;
    EVP_PKEY *public_key = d2i_PUBKEY(NULL, &cursor, der_length);
    assert(public_key);
    OPENSSL_free(der);

    /* Arbitrary test value confined to this in-memory transport. */
    const uint32_t pen = 0xfffffe;
    TeapEvidencePolicy missing_binding = {0};
    assert(teap_evidence_begin(&missing_binding, pen, true, false, device, ids[1],
                               1, 10, challenge_record) == -1);
    assert(!teap_evidence_allows_result(&missing_binding, 2));

    EvidenceRegistration entries[2] = {{.verification_key = public_key}};
    unsigned int fingerprint_length;
    assert(X509_digest(SSL_get_certificate(client), EVP_sha256(),
                       entries[0].certificate_sha256, &fingerprint_length));
    assert(fingerprint_length == EVIDENCE_DIGEST);
    memcpy(entries[0].device, device, sizeof(device));
    memcpy(entries[0].reference, reference, sizeof(reference));
    assert(!evidence_registry_select(client, entries, 1));
    assert(!evidence_registry_select(server, entries + 1, 1));
    entries[1] = entries[0];
    assert(!evidence_registry_select(server, entries, 2));
    const EvidenceRegistration *registration = evidence_registry_select(server, entries, 1);
    assert(registration == &entries[0]);

    for (unsigned reject = 0; reject <= 1; ++reject) {
        TeapEvidencePolicy policy = {0};
        size_t length, written;
        assert(!teap_evidence_begin(&policy, pen, true, true, device, ids[1],
                                    1, 10, challenge_record));
        assert(!teap_evidence_allows_result(&policy, 1));
        assert(SSL_write_ex(server, challenge_record, sizeof(challenge_record), &written));
        assert(written == sizeof(challenge_record));
        assert(SSL_read_ex(client, received, sizeof(received), &length));
        assert(teap_evidence_reply(pen - 1, true, true, received, length, device, ids[0], reference,
                                   signer, reply, &written) == -1);
        assert(teap_evidence_reply(pen, true, false, received, length, device, ids[0],
                                   reference, signer, reply, &written) == -1);
        assert(!teap_evidence_reply(pen, true, true, received, length, device, ids[0],
                                    reject ? bad_measurement : reference, signer, reply, &length));
        assert(SSL_write_ex(client, reply, length, &written) && written == length);
        assert(SSL_read_ex(server, received, sizeof(received), &length));
        TeapEvidencePolicy bad_length = policy;
        assert(teap_evidence_verify(&bad_length, received, length - 1, reference, public_key, 2) == -1);
        assert(!teap_evidence_allows_result(&bad_length, 2));
        assert(teap_evidence_verify(&policy, received, length, reference, public_key, 2) ==
               (reject ? -1 : 0));
        assert(teap_evidence_allows_result(&policy, 2) == !reject);
        assert(!teap_evidence_allows_result(&policy, 10));
    }
    for (unsigned reject = 0; reject <= 1; ++reject) {
        TeapEvidencePolicy policy = {0};
        uint8_t req[TEAP_EXPERIMENTAL_REQUEST], resp[TEAP_EXPERIMENTAL_REPLY_MAX];
        uint8_t wire[TEAP_EXPERIMENTAL_REQUEST];
        size_t length, written;
        assert(!teap_experimental_begin(&policy, 71, true, true, registration->device, ids[1], 1, 10, req));
        assert(!teap_evidence_allows_result(&policy, 2));
        assert(SSL_write_ex(server, req, sizeof(req), &written) && written == sizeof(req));
        assert(SSL_read_ex(client, wire, sizeof(wire), &length));
        wire[6] ^= 1;
        assert(teap_experimental_reply(true, true, wire, length, device, ids[0],
                                       reference, signer, resp, &written) == -1);
        wire[6] ^= 1;
        assert(!teap_experimental_reply(true, true, wire, length, device, ids[0],
                                        reject ? bad_measurement : reference, signer, resp, &length));
        assert(SSL_write_ex(client, resp, length, &written) && written == length);
        assert(SSL_read_ex(server, wire, sizeof(wire), &length));
        TeapEvidencePolicy mismatched = policy;
        wire[5] ^= 1;
        assert(teap_experimental_verify(&mismatched, wire, length, registration->reference, registration->verification_key, 2) == -1);
        assert(!teap_evidence_allows_result(&mismatched, 2));
        wire[5] ^= 1;
        assert(teap_experimental_verify(&policy, wire, length, registration->reference, registration->verification_key, 2) ==
               (reject ? -1 : 0));
        assert(teap_evidence_allows_result(&policy, 2) == !reject);
    }
    EVP_PKEY_free(public_key);
    EVP_PKEY_free(signer);
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    SSL_CTX *client_ctx = context(0), *server_ctx = context(1);
    SSL_CTX *contexts[] = {client_ctx, server_ctx};
    for (unsigned i = 0; i < 2; ++i) {
        assert(SSL_CTX_load_verify_locations(contexts[i], argv[3], NULL));
        assert(SSL_CTX_use_certificate_chain_file(contexts[i], argv[1]));
        assert(SSL_CTX_use_PrivateKey_file(contexts[i], argv[2], SSL_FILETYPE_PEM));
    }
    SSL *client = SSL_new(client_ctx), *server = SSL_new(server_ctx);
    assert(client && server);
    uint8_t seed[2][TEAP_SEED], id[2][TEAP_ID], cmk[2][TEAP_CMK], inner[TEAP_KEY] = {0};
    uint8_t msk[2][TEAP_KEY], emsk[2][TEAP_KEY], binding[TEAP_BINDING] = {0}, mac[TEAP_CMK];
    const uint8_t type = 0x37, outer_a[] = {1, 2}, outer_b[] = {3}, different_b[] = {4};
    assert(teap13_seed(client, seed[0]) == -1);
    handshake(client, server);

    SSL *ends[] = {client, server};
    for (unsigned i = 0; i < 2; ++i) {
        assert(!teap13_seed(ends[i], seed[i]));
        assert(!teap13_id(ends[i], id[i]));
        assert(!teap13_chain(ends[i], seed[i], inner, sizeof(inner), seed[i], cmk[i]));
        assert(!teap13_keys(ends[i], seed[i], msk[i], emsk[i]));
    }
    assert(!memcmp(id[0], id[1], TEAP_ID) && id[0][0] == type);
    assert(!memcmp(seed[0], seed[1], TEAP_SEED));
    assert(!memcmp(cmk[0], cmk[1], TEAP_CMK));
    assert(!memcmp(msk[0], msk[1], TEAP_KEY));
    assert(!memcmp(emsk[0], emsk[1], TEAP_KEY));
    assert(memcmp(msk[0], emsk[0], TEAP_KEY));
    uint8_t expected_context[TEAP_SEED + 32], expected[TEAP_SEED + TEAP_CMK];
    reference_export(client, "EXPORTER: teap session key seed", &type, 1,
                     expected_context, TEAP_SEED);
    reference_export(client, "TEAPbindkey@ietf.org", inner, sizeof(inner),
                     expected_context + TEAP_SEED, 32);
    reference_export(client, "EXPORTER: Inner Methods Compound Keys", expected_context,
                     sizeof(expected_context), expected, sizeof(expected));
    assert(!memcmp(seed[0], expected, TEAP_SEED));
    assert(!memcmp(cmk[0], expected + TEAP_SEED, TEAP_CMK));
    uint8_t expected_key[TEAP_KEY];
    reference_export(client, "EXPORTER: Session Key Generating Function", seed[0],
                     TEAP_SEED, expected_key, sizeof(expected_key));
    assert(!memcmp(msk[0], expected_key, TEAP_KEY));
    reference_export(client, "EXPORTER: Extended Session Key Generating Function", seed[0],
                     TEAP_SEED, expected_key, sizeof(expected_key));
    assert(!memcmp(emsk[0], expected_key, TEAP_KEY));
    reference_export(client, "EXPORTER_EAP_TLS_Method-Id", &type, 1, expected_key, sizeof(expected_key));
    assert(!memcmp(id[0] + 1, expected_key, TEAP_KEY));
    assert(!teap13_mac(client, cmk[0], binding, outer_a, sizeof(outer_a), outer_b, sizeof(outer_b), mac));
    assert(!teap13_verify(server, cmk[1], binding, outer_a, sizeof(outer_a), outer_b, sizeof(outer_b), mac));
    assert(teap13_verify(server, cmk[1], binding, outer_a, sizeof(outer_a), different_b, sizeof(different_b), mac) == -1);
    mac[0] ^= 1;
    assert(teap13_verify(server, cmk[1], binding, outer_a, sizeof(outer_a), outer_b, sizeof(outer_b), mac) == -1);

    /* Keyless second inner round: extend the existing history using zero IMSK. */
    uint8_t zero_context[TEAP_SEED + 32] = {0};
    memcpy(zero_context, seed[0], TEAP_SEED);
    reference_export(client, "EXPORTER: Inner Methods Compound Keys", zero_context,
                     sizeof(zero_context), expected, sizeof(expected));
    for (unsigned i = 0; i < 2; ++i) {
        assert(!teap13_chain(ends[i], seed[i], NULL, 0, seed[i], cmk[i]));
        assert(!memcmp(seed[i], expected, TEAP_SEED));
        assert(!memcmp(cmk[i], expected + TEAP_SEED, TEAP_CMK));
    }

    mock_evidence_tunnel(client, server, id);

    // Independent HMAC-SHA256 vector over the zeroed binding and ordered outer TLVs.
    for (unsigned i = 0; i < TEAP_CMK; ++i) cmk[0][i] = i;
    for (unsigned i = 0; i < TEAP_BINDING; ++i) binding[i] = i;
    assert(!teap13_mac(client, cmk[0], binding, outer_a, sizeof(outer_a), outer_b, sizeof(outer_b), mac));
    for (unsigned i = 0; i < TEAP_CMK; ++i) printf("%02x", mac[i]);
    putchar('\n');
    SSL_free(client);
    SSL_free(server);
    SSL_CTX_free(client_ctx);
    SSL_CTX_free(server_ctx);
}
