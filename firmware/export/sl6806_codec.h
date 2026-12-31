/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SL6806_CODEC_H
#define SL6806_CODEC_H
/* The SL6806 audio block's output level (target/arm/sl6801/yp4/
 * audiohw-yp4.c): 0.75 dB a step. At the bottom of the range it mutes. */
#define SL6806_VOLUME_MIN_CB    (-740)
AUDIOHW_SETTING(VOLUME, "dB", 0, 1, -74, 0, -25)
#ifdef HAVE_RECORDING
/* The tuner's inputs: gain codes 0..31, default 0 as in Y4-F-0231 (the step
 * is not measured); the microphone's Y4-F-0222: 0..127, 84 its top there */
#if INPUT_SRC_CAPS & SRC_CAP_MIC
#define AUDIOHW_CAPS (LIN_GAIN_CAP | MIC_GAIN_CAP)
AUDIOHW_SETTING(MIC_GAIN,   "", 0, 1, 0, 84, 72)
#else
#define AUDIOHW_CAPS LIN_GAIN_CAP
#endif
AUDIOHW_SETTING(LEFT_GAIN,  "", 0, 1, 0, 31, 0)
AUDIOHW_SETTING(RIGHT_GAIN, "", 0, 1, 0, 31, 0)
#endif
#endif
