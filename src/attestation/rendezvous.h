#ifndef RLAB_ATTESTATION_RENDEZVOUS_H
#define RLAB_ATTESTATION_RENDEZVOUS_H

#include "cak.h"

typedef enum {
    PAIR_WAITING,
    PAIR_OFFERING,
    PAIR_RECEIVED
} PairProgress;

typedef struct {
    CakDelivery delivery;
    uint8_t pair[EVIDENCE_ID];
    uint8_t sessions[2][EVIDENCE_SESSION];
    uint64_t deadlines[2];
    unsigned present;
} PairRendezvous;

/* Calls are serialized by the owner. Side and pair are from authenticated
 * registration, and the caller schedules bounded polling and expiry. */
int pair_rendezvous_record(PairRendezvous *wait, unsigned side,
                           const uint8_t session[EVIDENCE_SESSION], uint64_t now, uint64_t expires);
int pair_rendezvous_stage(PairRendezvous *wait, uint64_t generation, uint64_t now);
int pair_rendezvous_join(PairRendezvous *wait, const char *journal, unsigned side,
                         const uint8_t session[EVIDENCE_SESSION], uint64_t now,
                         uint64_t expires);
PairProgress pair_rendezvous_progress(PairRendezvous *wait, uint64_t now);
void pair_rendezvous_cancel(PairRendezvous *wait, unsigned side,
                            const uint8_t session[EVIDENCE_SESSION]);

#endif
