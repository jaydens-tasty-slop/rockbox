/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Rescue stub: the image's first sector (LARK_RESCUE_SIZE), ahead of
 * Rockbox. The boot chain's recovery image jumps here (vector word 1) as it
 * did into stock's application.
 *
 * PINNED (v2, 2026-11-14): the flasher (which writes its own copy where
 * there is no stub) and the host tools carry its sha256, and the port's
 * build script refuses a stub whose bytes differ. Until it ships, a change
 * of bytes re-pins them all and is proven on both players before it lands;
 * once shipped, never. Release packages leave this sector out (they
 * start at NOR 0x15000), and nothing rewrites it on an update, so USB
 * download mode stays within reach whatever is flashed behind it:
 *
 * - the boot mode word and the watchdog (~11 s, never fed here) come first:
 *   from then on any hang, fault or bad jump resets into download mode;
 * - USB power in and the on/off key or the pad's Down held for
 *   RESCUE_HOLD_STEPS checks 10 ms apart: download mode now. Plugging USB
 *   in starts a player that is off, so Down held while plugging in is
 *   enough;
 * - Rockbox's vector table implausible (erased or half-written flash, an
 *   ELF file, the wrong link address): download mode now with USB power
 *   in. On battery, power off instead: download mode has no timeout and
 *   would sit there unseen, screen off, until the cell is flat. Plugging
 *   USB in starts it again, into download mode;
 * - otherwise Rockbox's reset vector, the boot mode word still set (crt0
 *   sets it again and keeps it).
 *
 * Entered from the boot chain (PRIMASK set, its own stack, a stale VTOR,
 * 96 MHz) or from download mode by the host tools. It uses no stack and
 * takes no exception, writes nothing but the registers below, and leaves r0
 * to Rockbox. Its bytes depend on lark.h's register facts and the constants
 * here only, never on the rest of the build, so every build carries the
 * same stub (and the pin catches a lark.h change that would move them).
 */
#include "config.h"
#include "cpu.h"

/* lark.h's register names, as addresses here */
#undef LARK_REG
#define LARK_REG(a) (a)

#define WDT_ARM         (LARK_WDT_ENABLE | LARK_WDT_PERIOD(LARK_WDT_RECOVERY) | LARK_WDT_FEED)
#define WDT_NOW         (LARK_WDT_ENABLE | LARK_WDT_PERIOD(LARK_WDT_RESET_NOW))
#define PMU_WAKE_ON     (LARK_PMU_WAKE_BASE | LARK_PMU_WAKE_DC5V)  /* as power_off() */
#define OFF_SETTLE      50000           /* loops, >= 0.5 ms: wake, then off */
#define PMUADC_LADDER   ((1u << LARK_PMUADC_KEYS) | LARK_PMUADC_RUN)
#define PMUADC_KEYS     LARK_PMUADC_DATA(LARK_PMUADC_KEYS)
/* The ladder's window, ADC counts: the TS17's Down (button-ts17.c), the
 * TS28's Vol+ (0x2140, button-ts28.c) */
#define LADDER_DOWN     0x1d00          /* to 0x2500 */
#define LADDER_DOWN_SPAN 0x0800
#define SYST_CSR        0xe000e010      /* RVR +4, CVR +8 */
#define SYST_COUNTFLAG  (1 << 16)
#define SYST_10MS       (96000000 / 100) /* the boot chain's 96 MHz */

/* ~3.5 s from power-on in all: the boot chain takes ~2 s, and the PMU
 * resets the player at ~7 s. A power-on press is let go long before. */
#define RESCUE_HOLD_STEPS 150
#define RESCUE_VERSION  2

#define APP_BASE        (LARK_XIP_BASE + LARK_RESCUE_SIZE)

    .syntax unified
    .thumb
    .section .rescue,"ax",%progbits

    .global rescue_header
rescue_header:
    .word   LARK_RAM0_BASE + LARK_RAM0_SIZE @ stack pointer: unused
    .word   rescue_reset                    @ the boot chain's entry
    .ascii  "RBRS"                          @ the host tools' mark
    .word   RESCUE_VERSION

    .thumb_func
rescue_reset:
    cpsid   i
    ldr     r1, =LARK_BOOT_MODE
    ldr     r2, =LARK_BOOT_ADFU
    str     r2, [r1]
    ldr     r1, =LARK_WDT_CTL
    movs    r2, #WDT_ARM
    str     r2, [r1]

    ldr     r1, =LARK_PMU_DET                    @ no USB power: on at once
    ldr     r2, [r1]
    tst     r2, #LARK_PMU_DET_DC5V
    beq     app
    ldr     r1, =LARK_PMUADC_CTL                 @ the boot ROM leaves the ladder
    ldr     r2, [r1]                        @ sampled; make sure, and give it
    ldr     r3, =PMUADC_LADDER              @ a period for a fresh sample
    orrs    r2, r2, r3
    str     r2, [r1]
    ldr     r5, =SYST_CSR
    ldr     r2, =SYST_10MS - 1
    str     r2, [r5, #4]
    movs    r2, #0
    str     r2, [r5, #8]
    movs    r2, #5                          @ processor clock, enable
    str     r2, [r5]
    movs    r4, #RESCUE_HOLD_STEPS
    b       wait
hold:
    ldr     r1, =LARK_PMU_DET
    ldr     r2, [r1]
    tst     r2, #LARK_PMU_DET_DC5V
    beq     app
    ldr     r1, =LARK_PMU_KEY
    ldr     r2, [r1]
    tst     r2, #LARK_PMU_KEY_ONOFF
    bne     held
    ldr     r1, =PMUADC_KEYS
    ldr     r2, [r1]
    ubfx    r2, r2, #0, #LARK_PMUADC_BITS
    subs    r2, r2, #LADDER_DOWN
    cmp     r2, #LADDER_DOWN_SPAN
    bhs     app
held:
    subs    r4, r4, #1
    beq     adfu
wait:
    ldr     r2, [r5]                        @ reading clears COUNTFLAG
    tst     r2, #SYST_COUNTFLAG
    beq     wait
    b       hold

app:
    ldr     r1, =APP_BASE
    ldr     r2, [r1]                        @ stack pointer: in RAM0
    ldr     r3, =LARK_RAM0_BASE + 1
    subs    r2, r2, r3
    ldr     r3, =LARK_RAM0_SIZE
    cmp     r2, r3
    bhs     bad
    ldr     r2, [r1, #4]                    @ reset vector: Thumb, in the image
    tst     r2, #1
    beq     bad
    subs    r3, r2, r1
    ldr     r6, =LARK_XIP_SIZE - LARK_RESCUE_SIZE
    cmp     r3, r6
    bhs     bad
    bx      r2

bad:                                        @ no image to run
    ldr     r1, =LARK_PMU_DET
    ldr     r2, [r1]
    tst     r2, #LARK_PMU_DET_DC5V
    bne     adfu
    ldr     r1, =LARK_PMU_KEY                    @ a held key would wake it again
release:
    ldr     r2, [r1]
    tst     r2, #LARK_PMU_KEY_ONOFF
    bne     release
    ldr     r1, =LARK_PMU_WAKE
    ldr     r2, =PMU_WAKE_ON
    str     r2, [r1]
    ldr     r3, =OFF_SETTLE
settle:
    subs    r3, r3, #1
    bne     settle
    ldr     r1, =LARK_PMU_OFF
    str     r3, [r1]
    b       .                               @ still on: the watchdog's reset

adfu:
    ldr     r1, =LARK_WDT_CTL
    movs    r2, #WDT_NOW
    str     r2, [r1]
    b       .

    .ltorg
