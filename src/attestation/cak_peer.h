#ifndef RLAB_ATTESTATION_CAK_PEER_H
#define RLAB_ATTESTATION_CAK_PEER_H

#include "cak_wire.h"

typedef struct {
    CakMaterial material;
    uint8_t ack[CAK_ACK_WIRE];
    uint64_t generation, expires;
} CakPeerPending;

/* The caller supplies a locally configured pair, the TLS-derived Session-Id
 * and the monotonic send time of the poll that solicited this offer. */
int cak_peer_receive(CakPeerPending *pending, const char *journal,
                     const uint8_t *offer, size_t length, const uint8_t pair[EVIDENCE_ID],
                     const uint8_t session[EVIDENCE_SESSION], uint32_t maximum_ttl,
                     uint64_t poll_sent, uint64_t now);
bool cak_peer_live(CakPeerPending *pending, uint64_t now);
void cak_peer_cancel(CakPeerPending *pending);

#endif
