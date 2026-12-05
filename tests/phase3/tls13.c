#define _POSIX_C_SOURCE 200809L
#include "tls13.h"
#include "teap_experimental.h"
#include "registry.h"
#include "cak_peer.h"
#include "cak_ipc.h"
#include <sys/socket.h>
#include <unistd.h>
#include "generation.h"
#include "rendezvous.h"
#include "pair_exchange.h"
#include <time.h>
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

static void paired_delivery(SSL *clients[2], SSL *servers[2], const char *journal, char *const peer_journals[2])
{
    PairRendezvous wait = {.pair = {5}};
    uint8_t sessions[2][EVIDENCE_SESSION], peer_sessions[2][EVIDENCE_SESSION];
    CakMaterial material[2];
    CakPeerPending pending[2] = {0};
    uint8_t offer[CAK_OFFER_WIRE], received[CAK_OFFER_WIRE], ack[CAK_ACK_WIRE];
    uint64_t generation;
    uint32_t ttl;
    size_t length, written;

    for (unsigned side = 0; side < 2; ++side) {
        assert(!teap13_id(servers[side], sessions[side]));
        assert(!teap13_id(clients[side], peer_sessions[side]));
    }
    assert(memcmp(sessions[0], sessions[1], EVIDENCE_SESSION));
    assert(!pair_rendezvous_join(&wait, journal, 0, sessions[0], 1, 10));
    assert(pair_rendezvous_progress(&wait, 2) == PAIR_WAITING);
    assert(!pair_rendezvous_join(&wait, journal, 1, sessions[1], 2, 12));
    assert(pair_rendezvous_progress(&wait, 2) == PAIR_OFFERING);
    assert(!pair_rendezvous_join(&wait, journal, 0, sessions[0], 2, 100));
    assert(wait.delivery.receipt.generation == 1 && wait.delivery.receipt.expires == 10);
    for (unsigned side = 0; side < 2; ++side) {
        assert(!cak_wire_offer(&wait.delivery, side, sessions[side], 2, offer));
        assert(SSL_write_ex(servers[side], offer, sizeof(offer), &written) && written == sizeof(offer));
        assert(SSL_read_ex(clients[side], received, sizeof(received), &length));
        assert(cak_wire_accept(received, length, wait.pair, peer_sessions[1 - side], 0, 8,
                               &material[side], &generation, &ttl, ack) == -1);
        assert(cak_wire_accept(received, length, wait.pair, peer_sessions[side], 1, 8,
                               &material[side], &generation, &ttl, ack) == -1);
        assert(!cak_wire_accept(received, length, wait.pair, peer_sessions[side], 0, 8,
                                &material[side], &generation, &ttl, ack));
        assert(generation == 1 && ttl == 8);
        assert(!cak_peer_receive(&pending[side], peer_journals[side], received, length,
                                  wait.pair, peer_sessions[side], 8, 2, 3));
        assert(pending[side].expires == 10 && pending[side].generation == 1);
        assert(!memcmp(ack, pending[side].ack, sizeof(ack)));
        CakPeerPending restarted_peer = {0};
        assert(cak_peer_receive(&restarted_peer, peer_journals[side], received, length,
                                 wait.pair, peer_sessions[side], 8, 2, 3) == -1);
        int ipc[2];
        assert(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, ipc));
        CakIpcLease lease = {0};
        uid_t uid = geteuid();
        assert(cak_ipc_publish(ipc[0], uid, &pending[side], wait.pair, peer_sessions[side], 10) == -1);
        assert(cak_ipc_publish(ipc[0], uid, &pending[side], wait.pair, peer_sessions[1 - side], 3) == -1);
        assert(!cak_ipc_publish(ipc[0], uid, &pending[side], wait.pair, peer_sessions[side], 3));
        assert(cak_ipc_receive(ipc[1], uid ^ 1, wait.pair, peer_sessions[side], 0, 3, 8, &lease) == -1);
        assert(cak_ipc_receive(ipc[1], uid, wait.pair, peer_sessions[side], 1, 3, 8, &lease) == -1);
        assert(!cak_ipc_publish(ipc[0], uid, &pending[side], wait.pair, peer_sessions[side], 3));
        assert(!cak_ipc_receive(ipc[1], uid, wait.pair, peer_sessions[side], 0, 3, 8, &lease));
        assert(lease.generation == 1 && lease.expires == 10);
        assert(!memcmp(&lease.material, &pending[side].material, sizeof(lease.material)));
        cak_ipc_clear(&lease);
        close(ipc[0]);
        assert(cak_ipc_receive(ipc[1], uid, wait.pair, peer_sessions[side], 0, 3, 8, &lease) == -1);
        close(ipc[1]);
        assert(SSL_write_ex(clients[side], ack, sizeof(ack), &written) && written == sizeof(ack));
        assert(SSL_read_ex(servers[side], received, sizeof(received), &length));
        assert(!cak_wire_ack(&wait.delivery, side, received, length, 3));
        assert(pair_rendezvous_progress(&wait, 3) == (side ? PAIR_RECEIVED : PAIR_OFFERING));
    }
    assert(!memcmp(&material[0], &material[1], sizeof(material[0])));
    assert(pair_rendezvous_progress(&wait, 10) == PAIR_WAITING);
    assert(!memcmp(&wait.delivery.material, &(CakMaterial){0}, sizeof(CakMaterial)));
    for (unsigned side = 0; side < 2; ++side) {
        assert(!cak_peer_live(&pending[side], 10));
        assert(!memcmp(&pending[side].material, &(CakMaterial){0}, sizeof(CakMaterial)));
        cak_material_clear(&material[side]);
    }
    OPENSSL_cleanse(offer, sizeof(offer));
    OPENSSL_cleanse(received, sizeof(received));

    PairRendezvous restarted = {.pair = {5}};
    assert(!pair_rendezvous_join(&restarted, journal, 0, sessions[0], 11, 14));
    assert(!pair_rendezvous_join(&restarted, journal, 1, sessions[1], 11, 14));
    assert(restarted.delivery.receipt.generation == 2);
    assert(!cak_wire_offer(&restarted.delivery, 0, sessions[0], 12, offer));
    assert(!cak_delivery_ack(&restarted.delivery, 0, restarted.pair, sessions[0], 2, 12));
    assert(pair_rendezvous_progress(&restarted, 12) == PAIR_OFFERING);
    assert(pair_rendezvous_progress(&restarted, 14) == PAIR_WAITING);
    assert(!memcmp(&restarted.delivery.material, &(CakMaterial){0}, sizeof(CakMaterial)));
    OPENSSL_cleanse(offer, sizeof(offer));

    PairWorker worker = {.pair = {.pair = {5}}};
    PairExchange flows[2] = {0};
    uint8_t frame[CAK_FRAME_MAX], response[CAK_FRAME_MAX];
    size_t framesize;
    const uint8_t *value;
    assert(!pair_exchange_begin(&worker, &flows[0], journal, 0, sessions[0],
                                 10, 15, 25, frame, &framesize));
    assert(!cak_frame_decode(frame, framesize, CAK_FRAME_WAIT, 10, &value));
    assert(!pair_exchange_begin(&worker, &flows[1], journal, 1, sessions[1],
                                 90, 15, 25, frame, &framesize));
    PairProgress progress = PAIR_WAITING;
    const struct timespec pause = {.tv_nsec = 1000000};
    for (unsigned attempt = 0; progress == PAIR_WAITING && attempt < 2000; ++attempt) {
        assert(!pair_worker_poll(&worker, 16, &progress));
        if (progress == PAIR_WAITING)
            nanosleep(&pause, NULL);
    }
    assert(progress == PAIR_OFFERING && worker.pair.delivery.receipt.generation == 3);
    for (unsigned side = 0; side < 2; ++side) {
        uint8_t id = flows[side].identifier;
        size_t response_size = cak_frame_encode(response, CAK_FRAME_POLL, id, NULL, 0);
        assert(!pair_exchange_receive(&worker, &flows[side], response, response_size, id + 1,
                                       17, frame, &framesize));
        assert(!cak_frame_decode(frame, framesize, CAK_FRAME_OFFER, id + 1, &value));
        assert(cak_frame_decode(frame, framesize, CAK_FRAME_OFFER, id, &value) == -1);
        assert(!cak_frame_decode(frame, framesize, CAK_FRAME_OFFER, id + 1, &value));
        assert(!cak_wire_accept(value, CAK_OFFER_WIRE, worker.pair.pair, sessions[side], 2, 8,
                                &material[side], &generation, &ttl, ack));
        response_size = cak_frame_encode(response, CAK_FRAME_ACK, id + 1, ack, sizeof(ack));
        assert(!pair_exchange_receive(&worker, &flows[side], response, response_size, id + 2,
                                       17, frame, &framesize));
        assert(flows[side].complete == (side == 1));
        cak_material_clear(&material[side]);
    }
    size_t response_size = cak_frame_encode(response, CAK_FRAME_POLL, 12, NULL, 0);
    assert(!pair_exchange_receive(&worker, &flows[0], response, response_size, 13,
                                   17, frame, &framesize));
    assert(flows[0].complete && framesize == 0);
    pair_exchange_cancel(&worker, &flows[0]);
    assert(!worker.pair.present);
    OPENSSL_cleanse(frame, sizeof(frame));

    FILE *corrupt = fopen(journal, "a");
    assert(corrupt && fputc('3', corrupt) != EOF && !fclose(corrupt));
    assert(generation_reserve(journal, &generation) == -1);
}

int main(int argc, char **argv)
{
    assert(argc == 7);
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

    SSL *clients[] = {client, SSL_new(client_ctx)}, *servers[] = {server, SSL_new(server_ctx)};
    assert(clients[1] && servers[1]);
    handshake(clients[1], servers[1]);
    paired_delivery(clients, servers, argv[4], argv + 5);
    SSL_free(clients[1]);
    SSL_free(servers[1]);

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
