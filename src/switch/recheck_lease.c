#include "recheck_lease.h"

enum { LEASE_MAX_MS = 2000 };

bool recheck_lease_update(struct recheck_lease *lease, const struct recheck_scope *scope,
                          uint64_t sequence, uint64_t remaining_ms,
                          uint64_t request_at, uint64_t now)
{
    if (!scope->pair || !scope->connection[0] || !scope->connection[1] || !scope->key ||
        scope->pair != lease->scope.pair ||
        scope->connection[0] != lease->scope.connection[0] ||
        scope->connection[1] != lease->scope.connection[1] ||
        scope->key != lease->scope.key || sequence <= lease->last_sequence ||
        remaining_ms > LEASE_MAX_MS || request_at > now || now - request_at >= LEASE_MAX_MS ||
        (remaining_ms && (lease->revoked || now - request_at >= remaining_ms ||
                          remaining_ms > UINT64_MAX - request_at)))
        return false;
    lease->last_sequence = sequence;
    lease->expires = remaining_ms ? request_at + remaining_ms : 0;
    if (!remaining_ms)
        lease->revoked = true;
    return true;
}

enum recheck_gate recheck_lease_gate(const struct recheck_lease *lease, uint64_t now,
                                     uint64_t sa_key_generation, uint64_t sa_fresh_until,
                                     bool both_tx_rx)
{
    if (lease->revoked || lease->expires <= now)
        return RECHECK_CLOSED;
    if (both_tx_rx && sa_key_generation == lease->scope.key && sa_fresh_until > now)
        return RECHECK_MACSEC;
    return RECHECK_MKA_ONLY;
}
