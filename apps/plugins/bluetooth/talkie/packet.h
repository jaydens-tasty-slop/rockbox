/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the two players send each other, as bytes. Plain C. */
#ifndef TALKIE_PACKET_H
#define TALKIE_PACKET_H

#include <stdbool.h>
#include "adpcm.h"

#define SOUND_RATE      11025
#define SOUND_SAMPLES   352             /* in a packet: 31.9 ms */
#define PACKET_MS(packets) ((packets) * SOUND_SAMPLES * 1000 / SOUND_RATE)

#define SOUND_HEADER    7
#define SOUND_BYTES     (SOUND_HEADER + SOUND_SAMPLES / 2)

/* The first byte of a message */
enum
{
    MESSAGE_SOUND = 1,          /* SOUND_BYTES, sent once */
    MESSAGE_TALK,               /* begins or ends to talk; always arrives */
    MESSAGE_HEARD,              /* the listener's report, sent once */
};

struct sound_packet
{
    uint16_t number;            /* counts also those that were left out */
    uint8_t level;              /* 0..100, for the listener's display */
    struct adpcm_state start;
    const uint8_t *codes;
};

/* Encodes SOUND_SAMPLES; `encoder` goes on to the next packet. The number is
 * set when it is sent. */
void sound_pack(uint8_t *bytes, struct adpcm_state *encoder,
                const int16_t *samples, int level);
void sound_set_number(uint8_t *bytes, uint16_t number);
/* false: not a sound packet. `codes` points into `bytes`. */
bool sound_unpack(struct sound_packet *packet, const uint8_t *bytes, int size);

#endif
