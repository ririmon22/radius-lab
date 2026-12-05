#include "recheck_ledger.h"
#include "recheck_lease.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    struct recheck_ledger ledger = {
        .timing = {{10, 5, 40}, {15, 4, 50}},
    };
    const unsigned char credential[2][32] = {{1}, {2}};
    const unsigned char tunnel[2][32] = {{3}, {4}};
    struct recheck_scope scope = {.pair = 1, .connection = {11, 12}, .key = 13};
    struct recheck_lease lease = {.scope = scope};
    assert(recheck_lease_gate(&lease, 0, 13, 10, true) == RECHECK_CLOSED);
    for (unsigned side = 0; side < 2; side++) {
        struct recheck_trial trial = {scope.connection[side], 1, side};
        assert(recheck_bind(&ledger.endpoints[side], trial.connection, credential[side]));
        assert(recheck_ledger_start(&ledger, trial, 0));
        assert(!recheck_ledger_auth(&ledger, trial, true, credential[1 - side],
                                    tunnel[side], 0, 1));
        assert(recheck_ledger_auth(&ledger, trial, true, credential[side], tunnel[side], 0, 1));
        assert(!recheck_ledger_evidence_start(&ledger, trial, tunnel[1 - side], 1));
        assert(recheck_ledger_evidence_start(&ledger, trial, tunnel[side], 1));
        assert(recheck_ledger_evidence(&ledger, trial, tunnel[side], true, 0, 2));
    }
    uint64_t until = recheck_pair_deadline(ledger.endpoints, 80, 80, 20, 2);
    assert(until == 22 && recheck_lease_update(&lease, &scope, 1, until - 2, 2, 3));
    assert(recheck_lease_gate(&lease, 3, 12, 80, true) == RECHECK_MKA_ONLY);
    assert(recheck_lease_gate(&lease, 3, 13, 4, true) == RECHECK_MACSEC);
    assert(recheck_lease_gate(&lease, 4, 13, 4, true) == RECHECK_MKA_ONLY);
    struct recheck_trial refresh = {11, 2, 0};
    assert(recheck_ledger_start(&ledger, refresh, 11));
    assert(recheck_lease_gate(&lease, 11, 13, 80, true) == RECHECK_MACSEC);
    assert(!recheck_ledger_auth(&ledger, (struct recheck_trial){10, 2, 0},
                                false, NULL, NULL, 1, 12));
    assert(!recheck_ledger_auth(&ledger, (struct recheck_trial){11, 1, 0},
                                false, NULL, NULL, 1, 12));
    assert(recheck_ledger_auth(&ledger, refresh, false, NULL, NULL, 1, 12));
    assert(recheck_current(&ledger.endpoints[0], RECHECK_EVIDENCE, 12));
    assert(!recheck_pair_deadline(ledger.endpoints, 80, 80, 20, 12));
    assert(recheck_lease_update(&lease, &scope, 2, 0, 11, 12));
    assert(recheck_lease_gate(&lease, 12, 13, 80, true) == RECHECK_CLOSED);
    assert(!recheck_lease_update(&lease, &scope, 1, 20, 11, 12));
    assert(!recheck_lease_update(&lease, &scope, 3, 20, 11, 12));

    refresh.number = 3;
    assert(recheck_ledger_start(&ledger, refresh, 21));
    assert(recheck_ledger_auth(&ledger, refresh, true, credential[0], tunnel[0], 0, 22));
    assert(recheck_ledger_evidence_start(&ledger, refresh, tunnel[0], 22));
    assert(recheck_ledger_evidence(&ledger, refresh, tunnel[0], true, 0, 23));
    struct recheck_scope old = scope;
    scope.key++;
    lease = (struct recheck_lease){.scope = scope};
    until = recheck_pair_deadline(ledger.endpoints, 80, 80, 20, 23);
    assert(until == 41);
    assert(!recheck_lease_update(&lease, &old, 3, 18, 23, 24));
    assert(recheck_lease_update(&lease, &scope, 3, until - 23, 23, 24));
    assert(recheck_lease_gate(&lease, 24, 13, 80, true) == RECHECK_MKA_ONLY);
    assert(recheck_lease_gate(&lease, 24, 14, 80, true) == RECHECK_MACSEC);
    assert(recheck_lease_gate(&lease, 41, 14, 80, true) == RECHECK_CLOSED);
    puts("recheck admission: NAS-scoped failure, revoke, new-generation recovery and lease expiry passed");
}
