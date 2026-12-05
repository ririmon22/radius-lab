#ifndef RLAB_RECHECK_LEDGER_H
#define RLAB_RECHECK_LEDGER_H

#include "recheck.h"

struct recheck_trial {
    uint64_t connection, number;
    unsigned side;
};

struct recheck_ledger {
    struct recheck_endpoint endpoints[2];
    struct recheck_timing timing[RECHECK_COUNT];
    unsigned char tunnel[2][32];
    bool tunnel_bound[2];
};

/* Only an authenticated local NAS event may select the side and connection.
 * The caller must map the side to the configured port, never to EAP Identity. */
bool recheck_ledger_start(struct recheck_ledger *, struct recheck_trial, uint64_t now);
/* TLS success requires a certificate matching the registered side. A NAS
 * failure does not require a certificate or TLS session identifier. */
bool recheck_ledger_auth(struct recheck_ledger *, struct recheck_trial, bool success,
                        const unsigned char credential[32], const unsigned char tunnel[32],
                        uint32_t reason, uint64_t now);
bool recheck_ledger_evidence_start(struct recheck_ledger *, struct recheck_trial,
                                  const unsigned char tunnel[32], uint64_t now);
bool recheck_ledger_evidence(struct recheck_ledger *, struct recheck_trial,
                            const unsigned char tunnel[32], bool success,
                            uint32_t reason, uint64_t now);
#endif
