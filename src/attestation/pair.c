#include "pair.h"
#include <string.h>

void pair_cancel(PairReceipt *receipt)
{
    uint64_t generation = receipt->generation;
    *receipt = (PairReceipt){.generation = generation};
}

int pair_prepare(PairReceipt *receipt, const uint8_t pair[EVIDENCE_ID], uint64_t generation,
                 const uint8_t sessions[2][EVIDENCE_SESSION], const bool evaluated[2],
                 uint64_t now, uint64_t expires)
{
    if (generation <= receipt->generation || expires <= now || !evaluated[0] ||
        !evaluated[1] || !memcmp(sessions[0], sessions[1], EVIDENCE_SESSION)) return -1;
    *receipt = (PairReceipt){.generation = generation, .expires = expires, .active = true};
    memcpy(receipt->pair, pair, EVIDENCE_ID);
    memcpy(receipt->session, sessions, sizeof(receipt->session));
    return 0;
}

static bool live(PairReceipt *receipt, uint64_t now)
{
    if (receipt->active && now >= receipt->expires) pair_cancel(receipt);
    return receipt->active;
}

int pair_ack(PairReceipt *receipt, unsigned side, const uint8_t pair[EVIDENCE_ID],
             const uint8_t session[EVIDENCE_SESSION], uint64_t generation, uint64_t now)
{
    if (!live(receipt, now) || side >= 2 || generation != receipt->generation ||
        memcmp(receipt->pair, pair, EVIDENCE_ID) ||
        memcmp(receipt->session[side], session, EVIDENCE_SESSION)) return -1;
    receipt->received |= 1U << side;
    return 0;
}

bool pair_ready(PairReceipt *receipt, uint64_t now)
{
    return live(receipt, now) && receipt->received == 3;
}
