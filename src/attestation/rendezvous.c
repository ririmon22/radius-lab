#include "rendezvous.h"
#include "generation.h"

#include <string.h>

static void cancel(PairRendezvous *wait)
{
    cak_delivery_cancel(&wait->delivery);
    wait->present = 0;
    memset(wait->sessions, 0, sizeof(wait->sessions));
    memset(wait->deadlines, 0, sizeof(wait->deadlines));
}

PairProgress pair_rendezvous_progress(PairRendezvous *wait, uint64_t now)
{
    for (unsigned side = 0; side < 2; ++side) {
        if ((wait->present & (1U << side)) && now >= wait->deadlines[side]) {
            cancel(wait);
            return PAIR_WAITING;
        }
    }
    if (!wait->delivery.receipt.active)
        return PAIR_WAITING;
    return cak_delivery_ready(&wait->delivery, now) ? PAIR_RECEIVED : PAIR_OFFERING;
}

int pair_rendezvous_record(PairRendezvous *wait, unsigned side,
                           const uint8_t session[EVIDENCE_SESSION], uint64_t now, uint64_t expires)
{
    if (side >= 2 || expires <= now)
        return -1;
    pair_rendezvous_progress(wait, now);

    if (wait->present & (1U << side))
        return memcmp(wait->sessions[side], session, EVIDENCE_SESSION) ? -1 : 0;

    if ((wait->present & (1U << (1 - side))) &&
        !memcmp(wait->sessions[1 - side], session, EVIDENCE_SESSION))
        return -1;
    memcpy(wait->sessions[side], session, EVIDENCE_SESSION);
    wait->deadlines[side] = expires;
    wait->present |= 1U << side;
    return 0;
}

int pair_rendezvous_stage(PairRendezvous *wait, uint64_t generation, uint64_t now)
{
    pair_rendezvous_progress(wait, now);
    if (wait->present != 3 || wait->delivery.receipt.active)
        return -1;
    const bool evaluated[] = {true, true};
    uint64_t deadline = wait->deadlines[0] < wait->deadlines[1] ? wait->deadlines[0] : wait->deadlines[1];
    return cak_delivery_stage(&wait->delivery, wait->pair, generation, wait->sessions,
                              evaluated, now, deadline);
}

int pair_rendezvous_join(PairRendezvous *wait, const char *journal, unsigned side,
                         const uint8_t session[EVIDENCE_SESSION], uint64_t now, uint64_t expires)
{
    if (pair_rendezvous_record(wait, side, session, now, expires))
        return -1;
    if (wait->present != 3 || wait->delivery.receipt.active)
        return 0;

    uint64_t generation;
    if (generation_reserve(journal, &generation) || pair_rendezvous_stage(wait, generation, now)) {
        cancel(wait);
        return -1;
    }
    return 0;
}

void pair_rendezvous_cancel(PairRendezvous *wait, unsigned side,
                            const uint8_t session[EVIDENCE_SESSION])
{
    if (side < 2 && (wait->present & (1U << side)) &&
        !memcmp(wait->sessions[side], session, EVIDENCE_SESSION))
        cancel(wait);
}
