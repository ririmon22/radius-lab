#include "cak.h"

#include <openssl/rand.h>
#include <string.h>

void cak_material_clear(CakMaterial *material)
{
    OPENSSL_cleanse(material, sizeof(*material));
}

void cak_delivery_cancel(CakDelivery *delivery)
{
    cak_material_clear(&delivery->material);
    delivery->offered = 0;
    pair_cancel(&delivery->receipt);
}

static bool live(CakDelivery *delivery, uint64_t now)
{
    if (delivery->receipt.active && now >= delivery->receipt.expires)
        cak_delivery_cancel(delivery);
    return delivery->receipt.active;
}

int cak_delivery_stage(CakDelivery *delivery, const uint8_t pair[EVIDENCE_ID],
                       uint64_t generation, const uint8_t sessions[2][EVIDENCE_SESSION],
                       const bool evaluated[2], uint64_t now, uint64_t expires)
{
    if (live(delivery, now) ||
        pair_prepare(&delivery->receipt, pair, generation, sessions, evaluated, now, expires))
        return -1;

    if (RAND_priv_bytes(delivery->material.cak, CAK_AES128_LEN) != 1 ||
        RAND_bytes(delivery->material.ckn, CKN_LEN) != 1) {
        cak_delivery_cancel(delivery);
        return -1;
    }
    return 0;
}

int cak_delivery_offer(CakDelivery *delivery, unsigned side, const uint8_t pair[EVIDENCE_ID],
                       const uint8_t session[EVIDENCE_SESSION], uint64_t generation,
                       uint64_t now, CakMaterial *material)
{
    const PairReceipt *current = &delivery->receipt;
    cak_material_clear(material);
    if (!live(delivery, now) || side >= 2 || generation != current->generation ||
        memcmp(current->pair, pair, EVIDENCE_ID) ||
        memcmp(current->session[side], session, EVIDENCE_SESSION))
        return -1;

    *material = delivery->material;
    delivery->offered |= 1U << side;
    return 0;
}

int cak_delivery_ack(CakDelivery *delivery, unsigned side, const uint8_t pair[EVIDENCE_ID],
                     const uint8_t session[EVIDENCE_SESSION], uint64_t generation, uint64_t now)
{
    if (!live(delivery, now) || side >= 2 || !(delivery->offered & (1U << side)))
        return -1;
    return pair_ack(&delivery->receipt, side, pair, session, generation, now);
}

bool cak_delivery_ready(CakDelivery *delivery, uint64_t now)
{
    return live(delivery, now) && pair_ready(&delivery->receipt, now);
}
