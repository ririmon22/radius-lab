#ifndef RLAB_ATTESTATION_CAK_FRAME_H
#define RLAB_ATTESTATION_CAK_FRAME_H

#include "cak_wire.h"

typedef enum {
    CAK_FRAME_WAIT = 1,
    CAK_FRAME_POLL,
    CAK_FRAME_OFFER,
    CAK_FRAME_ACK
} CakFrameType;

enum { CAK_FRAME_HEADER = 14, CAK_FRAME_MAX = CAK_FRAME_HEADER + CAK_OFFER_WIRE };

size_t cak_frame_encode(uint8_t wire[CAK_FRAME_MAX], CakFrameType type, uint8_t identifier,
                        const uint8_t *value, size_t length);
int cak_frame_decode(const uint8_t *wire, size_t length, CakFrameType type, uint8_t identifier,
                     const uint8_t **value);

#endif
