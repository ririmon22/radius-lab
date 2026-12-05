#include "pair_exchange.h"

#include <string.h>

enum { MAX_ROUNDS = 64 };

void pair_exchange_cancel(PairWorker *worker, PairExchange *exchange)
{
    if (exchange->registered)
        pair_worker_cancel(worker, exchange->side, exchange->session);
    *exchange = (PairExchange){0};
}

static int request_next(PairWorker *worker, PairExchange *exchange,
                        uint8_t identifier, uint64_t now,
                        uint8_t wire[CAK_FRAME_MAX], size_t *length)
{
    OPENSSL_cleanse(wire, CAK_FRAME_MAX);
    *length = 0;
    PairProgress progress;
    if (pair_worker_poll(worker, now, &progress))
        goto fail;
    PairRendezvous *pair = &worker->pair;
    unsigned side = exchange->side;
    if (!(pair->present & (1U << side)) ||
        memcmp(pair->sessions[side], exchange->session, EVIDENCE_SESSION))
        goto fail;
    if (progress == PAIR_RECEIVED) {
        exchange->complete = true;
        return 0;
    }
    if (++exchange->rounds > MAX_ROUNDS)
        goto fail;
    exchange->identifier = identifier;

    if (progress == PAIR_OFFERING && !(pair->delivery.offered & (1U << side))) {
        uint8_t offer[CAK_OFFER_WIRE];
        if (cak_wire_offer(&pair->delivery, side, exchange->session, now, offer))
            goto fail;
        exchange->requested = CAK_FRAME_ACK;
        *length = cak_frame_encode(wire, CAK_FRAME_OFFER, identifier, offer, sizeof(offer));
        OPENSSL_cleanse(offer, sizeof(offer));
    } else {
        exchange->requested = CAK_FRAME_POLL;
        *length = cak_frame_encode(wire, CAK_FRAME_WAIT, identifier, NULL, 0);
    }
    return 0;

fail:
    pair_exchange_cancel(worker, exchange);
    return -1;
}

int pair_exchange_begin(PairWorker *worker, PairExchange *exchange, const char *journal,
                        unsigned side, const uint8_t session[EVIDENCE_SESSION],
                        uint8_t identifier, uint64_t now, uint64_t expires,
                        uint8_t request[CAK_FRAME_MAX], size_t *length)
{
    *length = 0;
    if (exchange->registered ||
        pair_worker_join(worker, journal, side, session, now, expires))
        return -1;
    *exchange = (PairExchange){.side = side, .registered = true};
    memcpy(exchange->session, session, EVIDENCE_SESSION);
    exchange->rounds = 1;
    exchange->identifier = identifier;
    exchange->requested = CAK_FRAME_POLL;
    *length = cak_frame_encode(request, CAK_FRAME_WAIT, identifier, NULL, 0);
    return 0;
}

int pair_exchange_receive(PairWorker *worker, PairExchange *exchange,
                          const uint8_t *response, size_t response_length,
                          uint8_t next_identifier, uint64_t now,
                          uint8_t request[CAK_FRAME_MAX], size_t *length)
{
    *length = 0;
    const uint8_t *value;
    if (!exchange->registered || exchange->complete || next_identifier == exchange->identifier ||
        cak_frame_decode(response, response_length, exchange->requested, exchange->identifier, &value) ||
        (exchange->requested == CAK_FRAME_ACK &&
         cak_wire_ack(&worker->pair.delivery, exchange->side, value, CAK_ACK_WIRE, now))) {
        pair_exchange_cancel(worker, exchange);
        return -1;
    }
    return request_next(worker, exchange, next_identifier, now, request, length);
}
