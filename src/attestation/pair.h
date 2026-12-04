#ifndef RLAB_PAIR_H
#define RLAB_PAIR_H
#include "evidence.h"

typedef struct {
    uint8_t pair[EVIDENCE_ID], session[2][EVIDENCE_SESSION];
    uint64_t generation, expires;
    unsigned received;
    bool active;
} PairReceipt;

/* A single verified pair owns this state. The caller persists the generation
 * floor across restarts and supplies both current, evaluated EAP sessions. */
int pair_prepare(PairReceipt *receipt, const uint8_t pair[EVIDENCE_ID], uint64_t generation,
                 const uint8_t sessions[2][EVIDENCE_SESSION], const bool evaluated[2],
                 uint64_t now, uint64_t expires);
int pair_ack(PairReceipt *receipt, unsigned side, const uint8_t pair[EVIDENCE_ID],
             const uint8_t session[EVIDENCE_SESSION], uint64_t generation, uint64_t now);
bool pair_ready(PairReceipt *receipt, uint64_t now);
void pair_cancel(PairReceipt *receipt);
#endif
