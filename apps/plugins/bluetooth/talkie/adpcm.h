/* SPDX-License-Identifier: GPL-2.0-or-later */
/* IMA ADPCM, mono: 4 bits a sample. Plain C. */
#ifndef TALKIE_ADPCM_H
#define TALKIE_ADPCM_H

#include <stdint.h>

/* A decoder that starts from the encoder's state before a packet decodes that
 * packet alone, whatever was lost before it: each packet carries this. */
struct adpcm_state
{
    int16_t predicted;
    uint8_t step_index;
};

/* `count` is even; two samples make a byte, the earlier in the low half */
void adpcm_encode(struct adpcm_state *state, const int16_t *samples, int count,
                  uint8_t *codes);
void adpcm_decode(struct adpcm_state *state, const uint8_t *codes, int count,
                  int16_t *samples);

#endif
