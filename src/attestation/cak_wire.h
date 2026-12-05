#ifndef RLAB_ATTESTATION_CAK_WIRE_H
#define RLAB_ATTESTATION_CAK_WIRE_H

#include "cak.h"

enum {
    CAK_ACK_WIRE = 2 + EVIDENCE_ID + EVIDENCE_SESSION + 8,
    CAK_OFFER_WIRE = CAK_ACK_WIRE + 4 + CAK_AES128_LEN + CKN_LEN
};

/* Call only on the already authenticated TLS channel. TTL is relative to
 * the sender's lease and must be capped by the receiver's session lifetime. */
int cak_wire_offer(CakDelivery *delivery, unsigned side, const uint8_t session[EVIDENCE_SESSION],
                   uint64_t now, uint8_t wire[CAK_OFFER_WIRE]);
int cak_wire_accept(const uint8_t *wire, size_t length, const uint8_t pair[EVIDENCE_ID],
                    const uint8_t session[EVIDENCE_SESSION], uint64_t floor, uint32_t maximum_ttl,
                    CakMaterial *material, uint64_t *generation, uint32_t *ttl,
                    uint8_t ack[CAK_ACK_WIRE]);
int cak_wire_ack(CakDelivery *delivery, unsigned side, const uint8_t *wire, size_t length,
                 uint64_t now);

#endif
