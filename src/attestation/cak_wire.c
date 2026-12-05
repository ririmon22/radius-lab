#include "cak_wire.h"

#include <string.h>

enum { VERSION = 1, OFFER = 1, ACK = 2, PAIR = 2, SESSION = PAIR + EVIDENCE_ID,
       GENERATION = SESSION + EVIDENCE_SESSION, TTL = GENERATION + 8, MATERIAL = TTL + 4 };

static void encode(uint8_t *out, size_t size, uint64_t value)
{
    while (size) {
        out[--size] = (uint8_t)value;
        value >>= 8;
    }
}

static uint64_t decode(const uint8_t *in, size_t size)
{
    uint64_t value = 0;
    for (size_t i = 0; i < size; ++i)
        value = (value << 8) | in[i];
    return value;
}

int cak_wire_offer(CakDelivery *delivery, unsigned side, const uint8_t session[EVIDENCE_SESSION],
                   uint64_t now, uint8_t wire[CAK_OFFER_WIRE])
{
    const PairReceipt *receipt = &delivery->receipt;
    OPENSSL_cleanse(wire, CAK_OFFER_WIRE);
    if (receipt->expires > now && receipt->expires - now > UINT32_MAX)
        return -1;

    CakMaterial material;
    if (cak_delivery_offer(delivery, side, receipt->pair, session, receipt->generation, now, &material))
        return -1;
    wire[0] = VERSION;
    wire[1] = OFFER;
    memcpy(wire + PAIR, receipt->pair, EVIDENCE_ID);
    memcpy(wire + SESSION, session, EVIDENCE_SESSION);
    encode(wire + GENERATION, 8, receipt->generation);
    encode(wire + TTL, 4, receipt->expires - now);
    memcpy(wire + MATERIAL, material.cak, CAK_AES128_LEN);
    memcpy(wire + MATERIAL + CAK_AES128_LEN, material.ckn, CKN_LEN);
    cak_material_clear(&material);
    return 0;
}

int cak_wire_accept(const uint8_t *wire, size_t length, const uint8_t pair[EVIDENCE_ID],
                    const uint8_t session[EVIDENCE_SESSION], uint64_t floor, uint32_t maximum_ttl,
                    CakMaterial *material, uint64_t *generation, uint32_t *ttl,
                    uint8_t ack[CAK_ACK_WIRE])
{
    cak_material_clear(material);
    memset(ack, 0, CAK_ACK_WIRE);
    *generation = 0;
    *ttl = 0;
    if (length != CAK_OFFER_WIRE || wire[0] != VERSION || wire[1] != OFFER ||
        memcmp(wire + PAIR, pair, EVIDENCE_ID) || memcmp(wire + SESSION, session, EVIDENCE_SESSION))
        return -1;

    uint64_t offer_generation = decode(wire + GENERATION, 8);
    uint32_t offer_ttl = (uint32_t)decode(wire + TTL, 4);
    if (offer_generation <= floor || !offer_ttl || offer_ttl > maximum_ttl)
        return -1;

    memcpy(material->cak, wire + MATERIAL, CAK_AES128_LEN);
    memcpy(material->ckn, wire + MATERIAL + CAK_AES128_LEN, CKN_LEN);
    *generation = offer_generation;
    *ttl = offer_ttl;
    memcpy(ack, wire, CAK_ACK_WIRE);
    ack[1] = ACK;
    return 0;
}

int cak_wire_ack(CakDelivery *delivery, unsigned side, const uint8_t *wire, size_t length,
                 uint64_t now)
{
    if (length != CAK_ACK_WIRE || wire[0] != VERSION || wire[1] != ACK)
        return -1;
    return cak_delivery_ack(delivery, side, wire + PAIR, wire + SESSION,
                            decode(wire + GENERATION, 8), now);
}
