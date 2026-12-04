#include "evidence.h"
#include "pair.h"
#include <assert.h>
#include <openssl/core_names.h>
#include <openssl/params.h>
#include <stdio.h>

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
    puts("mock Evidence and pair-generation unit tests: pass");
}
