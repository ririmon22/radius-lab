#ifndef RLAB_ATTESTATION_PAIR_EXCHANGE_H
#define RLAB_ATTESTATION_PAIR_EXCHANGE_H

#include "cak_frame.h"
#include "pair_worker.h"

typedef struct {
    uint8_t session[EVIDENCE_SESSION];
    uint8_t identifier;
    unsigned side, rounds;
    CakFrameType requested;
    bool registered, complete;
} PairExchange;

/* The owner supplies authenticated side/Session-Id and an immutable expiry.
 * Existing EAP retransmission caches must handle duplicate requests/responses
 * before invoking these methods. A negative return cancels the pair. */
int pair_exchange_begin(PairWorker *worker, PairExchange *exchange, const char *journal,
                        unsigned side, const uint8_t session[EVIDENCE_SESSION],
                        uint8_t identifier, uint64_t now, uint64_t expires,
                        uint8_t request[CAK_FRAME_MAX], size_t *length);
int pair_exchange_receive(PairWorker *worker, PairExchange *exchange,
                          const uint8_t *response, size_t response_length,
                          uint8_t next_identifier, uint64_t now,
                          uint8_t request[CAK_FRAME_MAX], size_t *length);
void pair_exchange_cancel(PairWorker *worker, PairExchange *exchange);

#endif
