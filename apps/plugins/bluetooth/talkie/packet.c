/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "packet.h"

/* type, number (2, low first), level, predicted (2), step index, codes */

static void put16(uint8_t *to, unsigned value)
{
    to[0] = value & 0xFF;
    to[1] = value >> 8 & 0xFF;
}

static unsigned get16(const uint8_t *from)
{
    return from[0] | from[1] << 8;
}

void sound_pack(uint8_t *bytes, struct adpcm_state *encoder,
                const int16_t *samples, int level)
{
    bytes[0] = MESSAGE_SOUND;
    put16(bytes + 1, 0);
    bytes[3] = level;
    put16(bytes + 4, (uint16_t)encoder->predicted);
    bytes[6] = encoder->step_index;
    adpcm_encode(encoder, samples, SOUND_SAMPLES, bytes + SOUND_HEADER);
}

void sound_set_number(uint8_t *bytes, uint16_t number)
{
    put16(bytes + 1, number);
}

bool sound_unpack(struct sound_packet *packet, const uint8_t *bytes, int size)
{
    if (size != SOUND_BYTES || bytes[0] != MESSAGE_SOUND)
        return false;
    packet->number = get16(bytes + 1);
    packet->level = bytes[3] > 100 ? 100 : bytes[3];
    packet->start.predicted = (int16_t)get16(bytes + 4);
    packet->start.step_index = bytes[6];
    packet->codes = bytes + SOUND_HEADER;
    return true;
}
