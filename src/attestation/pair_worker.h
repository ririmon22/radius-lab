#ifndef RLAB_ATTESTATION_PAIR_WORKER_H
#define RLAB_ATTESTATION_PAIR_WORKER_H

#include "rendezvous.h"

typedef struct PairGenerationJob PairGenerationJob;
typedef struct {
    PairRendezvous pair;
    PairGenerationJob *job;
} PairWorker;

/* Serial calls from the owner. The worker only operates on a journal pathname.
 * Run poll on session input and on the owner's expiry timer. */
int pair_worker_join(PairWorker *worker, const char *journal, unsigned side,
                     const uint8_t session[EVIDENCE_SESSION], uint64_t now, uint64_t expires);
int pair_worker_poll(PairWorker *worker, uint64_t now, PairProgress *progress);
void pair_worker_cancel(PairWorker *worker, unsigned side, const uint8_t session[EVIDENCE_SESSION]);

#endif
