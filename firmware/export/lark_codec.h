/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef LARK_CODEC_H
#define LARK_CODEC_H
/* Actions Lark on-chip DAC and ADC (firmware/target/arm/lark/audiohw-lark.c,
 * capture-lark.c). NOT FROM A DATASHEET: the steps and ranges below come
 * from the Lark clean room's facts and from measurement on the players,
 * as lark.h's do.
 *
 * Volume in the DAC's own level (0.375 dB steps down to -71.25 dB); the
 * lowest setting mutes. Centibels. (L-F-0005) */
#define LARK_VOLUME_MIN     (-720)
#define LARK_VOLUME_DEFAULT (-250)
AUDIOHW_SETTING(VOLUME, "dB", 0, 1, -72, 0, -25)
#ifdef HAVE_RECORDING
/* ADC gains in 0.1 dB, set in 0.5 dB steps (capture-lark.c), from the
 * fields' nominal gains (L-F-0051). The line input is a tuner's, whose
 * level is the board's: the board's config sets LARK_LINE_GAIN_DEFAULT to
 * suit it. */
#ifndef LARK_LINE_GAIN_DEFAULT
#define LARK_LINE_GAIN_DEFAULT 120
#endif
#define LARK_MIC_GAIN_DEFAULT 365
#define AUDIOHW_CAPS (LIN_GAIN_CAP | MIC_GAIN_CAP)
AUDIOHW_SETTING(LEFT_GAIN,  "dB", 1, 5, -120, 780, LARK_LINE_GAIN_DEFAULT)
AUDIOHW_SETTING(RIGHT_GAIN, "dB", 1, 5, -120, 780, LARK_LINE_GAIN_DEFAULT)
AUDIOHW_SETTING(MIC_GAIN,   "dB", 1, 5, -120, 840, LARK_MIC_GAIN_DEFAULT)
#endif
#endif
