/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef POWEROFF_YP4_H
#define POWEROFF_YP4_H

#include <stdint.h>

/* Stock's power-off sequence from SRAM (Y4-F-0124); interrupts masked and
 * the PMU held by the caller. Does not return. */
void yp4_poweroff_sequence(void) __attribute__((noreturn));

#ifdef YP3_DEV
/* TODO(cleanup): the dev build's progress mark (Y4-F-0158's measurement
 * 1): the sequence stores YP4_OFF_MARK_TAG | 0x400f70d0's low byte << 8 |
 * its step in this retained word; the next boot logs it. NULL: none. */
extern volatile uint32_t *yp4_poweroff_mark;
#define YP4_OFF_MARK_TAG    0x4f460000u     /* "OF" in bits 31:16 */
/* the dev log header's spare word, kept by resets that keep SRAM (dev-yp3.c) */
volatile uint32_t *yp4_dev_warm_mark(void);
#endif

#endif
