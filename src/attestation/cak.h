#ifndef RLAB_ATTESTATION_CAK_H
#define RLAB_ATTESTATION_CAK_H

#include "pair.h"

enum { CAK_AES128_LEN = 16, CKN_LEN = 32 };
typedef struct {
    uint8_t cak[CAK_AES128_LEN];
    uint8_t ckn[CKN_LEN];
} CakMaterial;

typedef struct {
    PairReceipt receipt;
    CakMaterial material;
    unsigned offered;
} CakDelivery;

/* Serialized by the pair owner. Restore the persisted generation floor before
 * issuing anything. Expiry uses the same monotonic clock as pair receipts. */
int cak_delivery_stage(CakDelivery *delivery, const uint8_t pair[EVIDENCE_ID],
                       uint64_t generation, const uint8_t sessions[2][EVIDENCE_SESSION],
                       const bool evaluated[2], uint64_t now, uint64_t expires);
int cak_delivery_offer(CakDelivery *delivery, unsigned side, const uint8_t pair[EVIDENCE_ID],
                       const uint8_t session[EVIDENCE_SESSION], uint64_t generation,
                       uint64_t now, CakMaterial *material);
int cak_delivery_ack(CakDelivery *delivery, unsigned side, const uint8_t pair[EVIDENCE_ID],
                     const uint8_t session[EVIDENCE_SESSION], uint64_t generation, uint64_t now);
bool cak_delivery_ready(CakDelivery *delivery, uint64_t now);
void cak_material_clear(CakMaterial *material);
void cak_delivery_cancel(CakDelivery *delivery);

#endif
