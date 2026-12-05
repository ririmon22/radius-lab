#include "evidence.h"
#include "cak.h"
#include "exchange.h"
#include "pair.h"
#include <assert.h>
#include <openssl/core_names.h>
#include <openssl/params.h>
#include <stdio.h>
#include <string.h>

static EVP_PKEY *key(void)
{
    EVP_PKEY *pkey = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "prime256v1");
    assert(pkey);
    return pkey;
}

int main(void)
{
    uint8_t id[EVIDENCE_ID] = {1}, session[2][EVIDENCE_SESSION] = {{0x37, 1}, {0x37, 2}};
    uint8_t reference[EVIDENCE_DIGEST] = {3}, wrong[EVIDENCE_DIGEST] = {4}, signature[72];
    EVP_PKEY *signer = key(), *other = key();
    EvidenceChallenge challenge;
    assert(!evidence_issue(&challenge, id, session[0], 1, 10));
    size_t len = sizeof(signature);
    assert(!evidence_sign(&challenge, reference, signer, signature, &len));
    assert(!evidence_accept(&challenge, reference, reference, signer, signature, len, 9));
    assert(evidence_accept(&challenge, reference, reference, signer, signature, len, 9) == -1);
    assert(!evidence_issue(&challenge, id, session[1], 1, 10));
    assert(evidence_accept(&challenge, reference, reference, signer, signature, len, 9) == -1);
    assert(!evidence_issue(&challenge, id, session[0], 1, 10));
    len = sizeof(signature);
    assert(!evidence_sign(&challenge, reference, signer, signature, &len));
    EvidenceChallenge expired = challenge, untrusted = challenge, unsound = challenge;
    assert(evidence_accept(&expired, reference, reference, signer, signature, len, 10) == -1);
    assert(evidence_accept(&untrusted, reference, reference, other, signature, len, 1) == -1);
    assert(evidence_accept(&unsound, wrong, reference, signer, signature, len, 1) == -1);
    uint8_t request[EVIDENCE_REQUEST_WIRE], reply[EVIDENCE_REPLY_WIRE_MAX];
    uint8_t wrong_device[EVIDENCE_ID] = {8};
    assert(!evidence_issue(&challenge, id, session[0], 1, 10));
    assert(!evidence_exchange_request(&challenge, request));
    assert(evidence_exchange_reply(request, sizeof(request), wrong_device, session[0],
                                   reference, signer, reply, &len) == -1);
    assert(evidence_exchange_reply(request, sizeof(request), id, session[1],
                                   reference, signer, reply, &len) == -1);
    assert(!evidence_exchange_reply(request, sizeof(request), id, session[0],
                                    reference, signer, reply, &len));
    EvidenceChallenge bad_wire = challenge, stale_wire = challenge;
    assert(evidence_exchange_accept(&bad_wire, reply, len - 1, reference, signer, 2) == -1);
    assert(evidence_exchange_accept(&bad_wire, reply, len, reference, signer, 2) == -1);
    assert(evidence_exchange_accept(&stale_wire, reply, len, reference, signer, 10) == -1);
    assert(!evidence_exchange_accept(&challenge, reply, len, reference, signer, 2));
    assert(evidence_exchange_accept(&challenge, reply, len, reference, signer, 2) == -1);
    EVP_PKEY_free(other);
    EVP_PKEY_free(signer);

    bool good[2] = {true, true}, bad[2] = {true, false};
    PairReceipt receipt = {0};
    assert(pair_prepare(&receipt, id, 1, session, bad, 1, 10) == -1);
    assert(!pair_prepare(&receipt, id, 1, session, good, 1, 10));
    assert(!pair_ack(&receipt, 0, id, session[0], 1, 2));
    assert(!pair_ready(&receipt, 2));
    assert(pair_ack(&receipt, 1, id, session[0], 1, 2) == -1);
    assert(!pair_ack(&receipt, 1, id, session[1], 1, 2));
    assert(pair_ready(&receipt, 2));
    assert(!pair_ready(&receipt, 10));
    assert(pair_ack(&receipt, 1, id, session[1], 1, 10) == -1);
    assert(pair_prepare(&receipt, id, 1, session, good, 10, 11) == -1);
    assert(!pair_prepare(&receipt, id, 2, session, good, 10, 11));
    assert(!pair_ready(&receipt, 10));
    CakDelivery delivery = {0};
    CakMaterial a, b;
    assert(cak_delivery_stage(&delivery, id, 1, session, bad, 1, 10) == -1);
    assert(!cak_delivery_stage(&delivery, id, 1, session, good, 1, 10));
    assert(cak_delivery_ack(&delivery, 0, id, session[0], 1, 2) == -1);
    assert(!cak_delivery_offer(&delivery, 0, id, session[0], 1, 2, &a));
    assert(!cak_delivery_ack(&delivery, 0, id, session[0], 1, 2));
    assert(!cak_delivery_ready(&delivery, 2));
    assert(cak_delivery_offer(&delivery, 1, id, session[0], 1, 2, &b) == -1);
    assert(!cak_delivery_offer(&delivery, 1, id, session[1], 1, 2, &b));
    assert(!memcmp(&a, &b, sizeof(a)));
    assert(!cak_delivery_ack(&delivery, 1, id, session[1], 1, 2));
    assert(cak_delivery_ready(&delivery, 2));
    assert(!cak_delivery_ready(&delivery, 10));
    CakMaterial cleared = {0};
    assert(!memcmp(&cleared, &delivery.material, sizeof(cleared)));
    assert(cak_delivery_stage(&delivery, id, 1, session, good, 10, 11) == -1);
    assert(!cak_delivery_stage(&delivery, id, 2, session, good, 10, 11));
    cak_delivery_cancel(&delivery);
    assert(!cak_delivery_ready(&delivery, 10));
    cak_material_clear(&a);
    cak_material_clear(&b);

    puts("mock Evidence, pair-generation and CAK delivery state unit tests: pass");
}
