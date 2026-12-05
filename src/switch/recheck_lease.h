#ifndef RLAB_RECHECK_LEASE_H
#define RLAB_RECHECK_LEASE_H

#include <stdbool.h>
#include <stdint.h>

struct recheck_scope {
    uint64_t pair, connection[2], key;
};

struct recheck_lease {
    struct recheck_scope scope;
    uint64_t last_sequence, expires;
    bool revoked;
};

enum recheck_gate { RECHECK_CLOSED, RECHECK_MKA_ONLY, RECHECK_MACSEC };

/* Callers authenticate the authority and bind the response to a fresh request
 * on this boot. request_at is the local send time, not a remote timestamp. */
bool recheck_lease_update(struct recheck_lease *, const struct recheck_scope *,
                          uint64_t sequence, uint64_t remaining_ms,
                          uint64_t request_at, uint64_t now);
enum recheck_gate recheck_lease_gate(const struct recheck_lease *, uint64_t now,
                                     uint64_t sa_key_generation, uint64_t sa_fresh_until,
                                     bool both_tx_rx);
#endif
