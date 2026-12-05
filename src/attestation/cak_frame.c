#include "cak_frame.h"

#include <string.h>

static const uint8_t tag[] = {'R', 'L', 'K', '5'};

static size_t size_for(CakFrameType type)
{
    switch (type) {
    case CAK_FRAME_WAIT:
    case CAK_FRAME_POLL:
        return 0;
    case CAK_FRAME_OFFER:
        return CAK_OFFER_WIRE;
    case CAK_FRAME_ACK:
        return CAK_ACK_WIRE;
    default:
        return SIZE_MAX;
    }
}

static uint8_t code_for(CakFrameType type)
{
    return type == CAK_FRAME_WAIT || type == CAK_FRAME_OFFER ? 1 : 2;
}

size_t cak_frame_encode(uint8_t wire[CAK_FRAME_MAX], CakFrameType type, uint8_t identifier,
                        const uint8_t *value, size_t length)
{
    if (length > CAK_OFFER_WIRE || length != size_for(type) || (length && !value))
        return 0;

    size_t eap_length = CAK_FRAME_HEADER - 4 + length;
    wire[0] = 0x80;
    wire[1] = 9;
    wire[2] = (uint8_t)(eap_length >> 8);
    wire[3] = (uint8_t)eap_length;
    wire[4] = code_for(type);
    wire[5] = identifier;
    wire[6] = wire[2];
    wire[7] = wire[3];
    wire[8] = 255;
    memcpy(wire + 9, tag, sizeof(tag));
    wire[13] = (uint8_t)type;
    if (length)
        memcpy(wire + CAK_FRAME_HEADER, value, length);
    return CAK_FRAME_HEADER + length;
}

int cak_frame_decode(const uint8_t *wire, size_t length, CakFrameType type, uint8_t identifier,
                     const uint8_t **value)
{
    *value = NULL;
    if (length < CAK_FRAME_HEADER || length > CAK_FRAME_MAX ||
        length - CAK_FRAME_HEADER != size_for(type) ||
        wire[0] != 0x80 || wire[1] != 9 ||
        ((size_t)wire[2] << 8 | wire[3]) != length - 4 ||
        wire[4] != code_for(type) || wire[5] != identifier ||
        wire[6] != wire[2] || wire[7] != wire[3] || wire[8] != 255 ||
        memcmp(wire + 9, tag, sizeof(tag)) || wire[13] != (uint8_t)type)
        return -1;
    *value = wire + CAK_FRAME_HEADER;
    return 0;
}
