/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef DAC_LARK_H
#define DAC_LARK_H

#include <stdbool.h>
#include "config.h"

/* audiohw-lark.c, for pcm-lark.c */
void lark_dac_init(void);           /* clocks and reference, at pcm_init */
void lark_dac_power_up(void);       /* output stage, at pcm_postinit */
void lark_dac_set_rate(unsigned long rate);     /* 44100 or 48000 */
void lark_dac_dma_mode(void);       /* FIFO0 fed by 16-bit DMA */
/* and for capture-lark.c: the ADC runs from the same audio PLL, at 44.1 kHz
 * while ON; off, the PLL follows the DAC's rate again */
void lark_audio_pll_capture(bool on);

/* pcm-lark.c, for capture-lark.c too: stops audio DMA channel CH once its
 * transfer has ended (the caller has turned its refill off) */
void lark_audio_dma_stop(int ch);

/* A player with a speaker: pcm-lark.c says when the DAC starts and stops
 * playing (also from its interrupt), and audiohw-lark.c switches the
 * target's amplifier, lark_speaker_amp() */
#ifdef HAVE_SPEAKER
void lark_dac_playing(bool playing);
void lark_speaker_amp(bool on);
#else
static inline void lark_dac_playing(bool playing) { (void)playing; }
#endif

#endif /* DAC_LARK_H */
