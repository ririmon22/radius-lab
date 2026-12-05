#include "recheck_ledger.h"

#include <string.h>

static struct recheck_endpoint *endpoint(struct recheck_ledger *ledger, struct recheck_trial trial)
{
    if (trial.side >= 2 || !trial.connection ||
        ledger->endpoints[trial.side].generation != trial.connection)
        return NULL;
    return &ledger->endpoints[trial.side];
}

bool recheck_ledger_start(struct recheck_ledger *ledger, struct recheck_trial trial, uint64_t now)
{
    struct recheck_endpoint *ep = endpoint(ledger, trial);
    if (!ep || !recheck_begin(ep, RECHECK_AUTH, &ledger->timing[RECHECK_AUTH], trial.number, now))
        return false;
    ledger->tunnel_bound[trial.side] = false;
    ep->track[RECHECK_EVIDENCE].pending_until = 0;
    return true;
}

bool recheck_ledger_auth(struct recheck_ledger *ledger, struct recheck_trial trial, bool success,
                        const unsigned char credential[32], const unsigned char tunnel[32],
                        uint32_t reason, uint64_t now)
{
    struct recheck_endpoint *ep = endpoint(ledger, trial);
    if (!ep || (success && (!credential || !tunnel ||
                            memcmp(credential, ep->credential, sizeof(ep->credential)))))
        return false;
    if (!recheck_publish(ep, RECHECK_AUTH, &ledger->timing[RECHECK_AUTH],
                         trial.connection, ep->credential, trial.number,
                         success ? RECHECK_PASS : RECHECK_FAIL, reason, now))
        return false;
    if (success)
        memcpy(ledger->tunnel[trial.side], tunnel, sizeof(ledger->tunnel[trial.side]));
    ledger->tunnel_bound[trial.side] = success;
    return true;
}

static struct recheck_endpoint *evidence_endpoint(struct recheck_ledger *ledger,
                                                 struct recheck_trial trial,
                                                 const unsigned char tunnel[32])
{
    struct recheck_endpoint *ep = endpoint(ledger, trial);
    if (!ep || !tunnel || !ledger->tunnel_bound[trial.side] ||
        ep->track[RECHECK_AUTH].published.trial != trial.number ||
        ep->track[RECHECK_AUTH].last_trial != trial.number ||
        memcmp(tunnel, ledger->tunnel[trial.side], sizeof(ledger->tunnel[trial.side])))
        return NULL;
    return ep;
}

bool recheck_ledger_evidence_start(struct recheck_ledger *ledger, struct recheck_trial trial,
                                  const unsigned char tunnel[32], uint64_t now)
{
    struct recheck_endpoint *ep = evidence_endpoint(ledger, trial, tunnel);
    return ep && recheck_begin(ep, RECHECK_EVIDENCE, &ledger->timing[RECHECK_EVIDENCE],
                               trial.number, now);
}

bool recheck_ledger_evidence(struct recheck_ledger *ledger, struct recheck_trial trial,
                            const unsigned char tunnel[32], bool success,
                            uint32_t reason, uint64_t now)
{
    struct recheck_endpoint *ep = evidence_endpoint(ledger, trial, tunnel);
    return ep && recheck_publish(ep, RECHECK_EVIDENCE, &ledger->timing[RECHECK_EVIDENCE],
                                 trial.connection, ep->credential, trial.number,
                                 success ? RECHECK_PASS : RECHECK_FAIL, reason, now);
}
