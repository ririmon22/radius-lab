#include "recheck.h"

#include <assert.h>
#include <stdio.h>

static const struct recheck_timing auth = {10, 5, 40}, evidence = {15, 4, 50};
static const unsigned char credential[2][32] = {{1}, {2}};

static void publish(struct recheck_endpoint *endpoint, enum recheck_kind kind,
                    uint64_t trial, enum recheck_result result, uint64_t now)
{
    const struct recheck_timing *timing = kind == RECHECK_AUTH ? &auth : &evidence;
    assert(recheck_publish(endpoint, kind, timing, endpoint->generation,
                           endpoint->credential, trial, result, 1, now));
}

static uint64_t lease(const struct recheck_endpoint endpoints[2], uint64_t now)
{
    return recheck_pair_deadline(endpoints, 100, 120, 10, now);
}

int main(void)
{
    struct recheck_endpoint endpoints[2] = {0};
    struct recheck_endpoint *a = &endpoints[0];
    assert(!lease(endpoints, 0));
    for (unsigned i = 0; i < 2; i++) {
        struct recheck_endpoint *endpoint = &endpoints[i];
        assert(recheck_bind(endpoint, 1, credential[i]));
        assert(!recheck_begin(endpoint, RECHECK_EVIDENCE, &evidence, 1, 0));
        assert(recheck_begin(endpoint, RECHECK_AUTH, &auth, 1, 0));
        publish(endpoint, RECHECK_AUTH, 1, RECHECK_PASS, 1);
        assert(recheck_begin(endpoint, RECHECK_EVIDENCE, &evidence, 1, 1));
        publish(endpoint, RECHECK_EVIDENCE, 1, RECHECK_PASS, 2);
    }
    assert(lease(endpoints, 2) == 12);
    assert(recheck_pair_deadline(endpoints, 8, 7, 10, 2) == 7);
    assert(recheck_begin(a, RECHECK_AUTH, &auth, 2, 14));
    assert(lease(endpoints, 14) == 24);
    publish(a, RECHECK_AUTH, 2, RECHECK_PASS, 15);
    assert(recheck_begin(a, RECHECK_EVIDENCE, &evidence, 2, 16));
    assert(lease(endpoints, 16) == 26);
    publish(a, RECHECK_EVIDENCE, 2, RECHECK_FAIL, 17);
    assert(!lease(endpoints, 17));
    assert(!recheck_publish(a, RECHECK_EVIDENCE, &evidence, 1, credential[0],
                            2, RECHECK_PASS, 0, 18));
    assert(recheck_begin(a, RECHECK_EVIDENCE, &evidence, 3, 31));
    assert(!recheck_publish(a, RECHECK_EVIDENCE, &evidence, 1, credential[0],
                            2, RECHECK_PASS, 0, 32));
    publish(a, RECHECK_EVIDENCE, 3, RECHECK_PASS, 32);
    assert(lease(endpoints, 32) == 41);
    assert(recheck_begin(a, RECHECK_AUTH, &auth, 3, 33));
    publish(a, RECHECK_AUTH, 3, RECHECK_FAIL, 34);
    assert(recheck_current(a, RECHECK_EVIDENCE, 34));
    assert(!lease(endpoints, 34));
    assert(recheck_begin(&endpoints[1], RECHECK_AUTH, &auth, 2, 36));
    assert(recheck_due(&endpoints[1], RECHECK_AUTH, 46));
    assert(!recheck_publish(&endpoints[1], RECHECK_AUTH, &auth, 1, credential[1],
                            2, RECHECK_PASS, 0, 46));
    assert(recheck_begin(a, RECHECK_AUTH, &auth, 4, 46));
    publish(a, RECHECK_AUTH, 4, RECHECK_PASS, 47);
    assert(!lease(endpoints, 47));
    assert(recheck_begin(&endpoints[1], RECHECK_AUTH, &auth, 3, 47));
    publish(&endpoints[1], RECHECK_AUTH, 3, RECHECK_PASS, 48);
    assert(lease(endpoints, 48) == 52);
    assert(recheck_bind(a, 2, credential[1]));
    assert(recheck_begin(a, RECHECK_AUTH, &auth, 1, 49));
    assert(!recheck_publish(a, RECHECK_AUTH, &auth, 1, credential[0],
                            1, RECHECK_PASS, 0, 50));
    assert(!recheck_publish(a, RECHECK_AUTH, &auth, 2, credential[0],
                            1, RECHECK_PASS, 0, 50));
    assert(!lease(endpoints, 50));
    puts("recheck: initial deny, refresh, explicit failures, silence, recovery and stale results passed");
}
