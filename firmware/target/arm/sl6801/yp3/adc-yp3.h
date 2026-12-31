/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ADC_YP3_H
#define ADC_YP3_H

#include <stdbool.h>

/* General-purpose ADC controller (not the codec's audio ADC). Per channel,
 * 0x10 apart: +0x24 holds the latest sample. Channel 1 is the key ladder on
 * GPIO3.0, channel 0 the YP3-V's second ladder on GPIO1.30 (F-0258); the
 * button scan reads their samples directly. Not from a datasheet (there is
 * no documentation): these definitions were worked out on the hardware and
 * from the SoC's behaviour; the names are ours. */
#define ADC_BASE        0x40096000u
#define ADC_CH_SAMPLE(ch) (ADC_BASE + 0x24u + (ch) * 0x10u)
#define ADC_KEY_CHANNEL 1u
#define ADC_KEY_SAMPLE  ADC_CH_SAMPLE(ADC_KEY_CHANNEL)
#define ADC_KEY2_CHANNEL 0u
#define ADC_KEY2_SAMPLE ADC_CH_SAMPLE(ADC_KEY2_CHANNEL)
#if defined(SL6801_CHIP) && SL6801_CHIP == 6806
/* SL6806 (YP4): two key ladders, channels 0 and 9 (Y4-F-0029). */
#define YP4_ADC_KEY_CH0 0u
#define YP4_ADC_KEY_CH1 9u
#endif

/* Registers and set-up values (F-0019, F-0020; the SL6806's block is the
 * same, Y4-F-0028). Field meanings are unknown; the values are those shown
 * to convert the YP3's key channel. */
#define ADC_CTRL        (ADC_BASE + 0x00u)  /* bit n: channel n enabled */
#define ADC_CTRL_INIT   0x80180000u
#define ADC_RUN         (ADC_BASE + 0x04u)  /* 0 while set up */
#define ADC_RUN_VALUE   0xa800u             /* then converts continuously */
#define ADC_REG_0C      (ADC_BASE + 0x0cu)
#define ADC_MODE0       (ADC_BASE + 0x10u)  /* 4-bit mode, channels 0..7 */
#define ADC_MODE1       (ADC_BASE + 0x18u)  /* channels 8..9 */
#define ADC_CH_CONFIG(ch) (ADC_BASE + 0x20u + (ch) * 0x10u)
/* The YP3's key channel (F-0036). TODO(yp4): the YP4's is not given. */
#define ADC_KEY_CONFIG  0x0fff0030u
#define ADC_CHANNELS    10u
#define ADC_GATE_SETTLE_US 50u              /* F-0020 step 1 */
#define ADC_SETTLE_US   5000u               /* F-0020 step 4 */
/* Interrupt status words; writing back what was read retires the
 * interrupt (F-0019, measured). */
#define ADC_STATUS0     (ADC_BASE + 0x14u)
#define ADC_STATUS1     (ADC_BASE + 0x1cu)

/* True once adc_init() completed the controller sequence. */
bool yp3_adc_ready(void);
/* ADC interrupt (IRQ20) handler, installed at runtime by adc_init(). */
void yp3_adc_irq(void);

#endif
