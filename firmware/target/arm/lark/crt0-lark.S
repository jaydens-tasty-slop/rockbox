/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "config.h"
#include "cpu.h"

/* Cortex-M registers, by the names regs/cortex-m gives them (its headers
 * are C only) */
#define CM_SCB_VTOR     0xe000ed08
#define CM_SCB_CPACR    0xe000ed88
#define CM_FPU_FPCCR    0xe000ef34
#define CM_SYSTICK_CSR  0xe000e010
#define CM_NVIC_ICER0   0xe000e180
#define CM_NVIC_ICPR0   0xe000e280

/* lark.h's register names, as addresses here */
#undef LARK_REG
#define LARK_REG(a) (a)

    .syntax unified
    .text

/* Implementation-specific vectors, after the 16 architectural ones
 * (vectors-arm-micro.S). Handlers default to UIE (irqhandlers-lark.c). */
    .section .vectors.platform,"ax",%progbits
    .global __vectors_platform
__vectors_platform:
    .word   UIE                     /* [ 0] */
    .word   wdt_irq_handler         /* [ 1] */
    .word   timer0_irq_handler      /* [ 2] */
    .word   timer1_irq_handler      /* [ 3] */
    .word   UIE                     /* [ 4] */
    .word   UIE                     /* [ 5] */
    .word   UIE                     /* [ 6] */
    .word   rtc_irq_handler         /* [ 7] */
    .word   UIE                     /* [ 8] */
    .word   UIE                     /* [ 9] */
    .word   UIE                     /* [10] */
    .word   usb_irq_handler         /* [11] */
    .word   UIE                     /* [12] */
    .word   UIE                     /* [13] */
    .word   UIE                     /* [14] */
    .word   UIE                     /* [15] */
    .word   sd0_irq_handler         /* [16] */
    .word   sd1_irq_handler         /* [17] */
    .word   i2c0_irq_handler        /* [18] */
    .word   i2c1_irq_handler        /* [19] */
    .word   UIE                     /* [20] */
    .word   UIE                     /* [21] */
    .word   uart0_irq_handler       /* [22] */
    .word   uart1_irq_handler       /* [23] */
    .word   UIE                     /* [24] */
    .word   UIE                     /* [25] */
    .word   UIE                     /* [26] */
    .word   dma0_irq_handler        /* [27] */
    .word   UIE                     /* [28] */
    .word   dma2_irq_handler        /* [29] */
    .word   dma3_irq_handler        /* [30] */
    .word   dma4_irq_handler        /* [31] */
    .word   dma5_irq_handler        /* [32] */
    .word   dma6_irq_handler        /* [33] */
    .word   dma7_irq_handler        /* [34] */
    .word   dma8_irq_handler        /* [35] */
    .word   UIE                     /* [36] */
    .word   gpio_irq_handler        /* [37] */
    .word   UIE                     /* [38] */
    .word   UIE                     /* [39] */
    .word   dac_irq_handler         /* [40] */
    .word   UIE                     /* [41] */
    .word   UIE                     /* [42] */
    .word   lcd_irq_handler         /* [43] */
    .word   UIE                     /* [44] */
    .word   UIE                     /* [45] */
    .word   UIE                     /* [46] */
    .word   UIE                     /* [47] */
    .word   UIE                     /* [48] */
    .word   UIE                     /* [49] */
    .word   UIE                     /* [50] */
    .word   pmuadc_irq_handler      /* [51] */
    .word   UIE                     /* [52] */
    .word   UIE                     /* [53] */
    .word   UIE                     /* [54] */
    .word   UIE                     /* [55] */
    .word   bt_irq_handler          /* [56] */
    .word   UIE                     /* [57] */
    .word   UIE                     /* [58] */
    .word   UIE                     /* [59] */
    .word   UIE                     /* [60] */
    .word   UIE                     /* [61] */
    .word   UIE                     /* [62] */
    .word   UIE                     /* [63] */

/*
 * Entered from either of:
 * - the boot chain: stock's recovery image jumps to the reset vector with
 *   PRIMASK set, BASEPRI 0x20, its own stack (PSP) in use, VTOR pointing at
 *   its now unmapped vector table, its timer interrupt live and the boot
 *   ROM's watchdog running (~11 s);
 * - a host's run of the image over USB download mode: interrupts masked
 *   and the ROM's watchdog running.
 * Nothing here may rely on the caller's stack or vector table.
 */
    .section .init,"ax",%progbits
    .global reset_handler
    .type reset_handler, function
reset_handler:
    cpsid   i
    movs    r0, #0
    msr     basepri, r0

    ldr     r0, =CM_SCB_VTOR            @ our table, in flash
    ldr     r1, =__vectors_arm
    str     r1, [r0]

    ldr     r0, =irqstackend            @ run on our own stack (MSP)
    msr     msp, r0
    movs    r0, #0
    msr     control, r0
    isb

    /* All code is soft-float; a plugin built for the FPU turns access on
     * for its own thread (lib/plugin_fpu.h). So: FP access off, no
     * automatic or lazy FP state stacking, and no lazy save left pending
     * by the caller (it would land on the caller's stack). */
    ldr     r0, =CM_SCB_CPACR           @ CP10, CP11 no access
    ldr     r1, [r0]
    bic     r1, r1, #0x00f00000
    str     r1, [r0]
    ldr     r0, =CM_FPU_FPCCR           @ ASPEN, LSPEN, LSPACT
    ldr     r1, [r0]
    bic     r1, r1, #0xc0000000
    bic     r1, r1, #1
    str     r1, [r0]
    dsb
    isb

    ldr     r0, =CM_SYSTICK_CSR         @ SysTick off
    movs    r1, #0
    str     r1, [r0]
    ldr     r0, =CM_NVIC_ICER0          @ ICER0..1: disable all 64
    ldr     r1, =CM_NVIC_ICPR0          @ ICPR0..1: unpend them
    mvn     r2, #0
    str     r2, [r0]
    str     r2, [r0, #4]
    str     r2, [r1]
    str     r2, [r1, #4]
    dsb
    isb

    ldr     r0, =LARK_WDT_CTL
#ifdef LARK_RECOVERY_WATCHDOG
#ifdef LARK_FAILSAFE
    /* A failsafe build never resets into download mode unasked: the stub's
     * boot mode word goes, so a hang from here on (the watchdog's reset,
     * LARK_WDT_RECOVERY, ~11 s) boots normally, and the running mark
     * (lark_failsafe_boot(), below) turns that boot into a power-off. */
    ldr     r1, =LARK_BOOT_MODE
    movs    r2, #0
    str     r2, [r1]
#else
    /* From here on any hang or reset returns to USB download mode (on
     * battery a normal boot, from system_init() on: boot_mode_update()):
     * the bootloader enters it when it finds the boot mode word, and the
     * watchdog (LARK_WDT_RECOVERY, ~11 s) provides the reset. */
    ldr     r1, =LARK_BOOT_MODE
    ldr     r2, =LARK_BOOT_ADFU
    str     r2, [r1]
#endif
    movs    r1, #(LARK_WDT_ENABLE | LARK_WDT_PERIOD(LARK_WDT_RECOVERY) | LARK_WDT_FEED)
#else
    movs    r1, #0                      @ off
#endif
    str     r1, [r0]
#ifdef LARK_FAILSAFE
    bl      lark_failsafe_boot          @ the stack only: no data or bss yet
#endif

    ldr     r0, =_iramstart             @ IRAM code and data from flash
    ldr     r1, =_iramend
    ldr     r2, =_iramcopy
    bl      area_copy

    /* PSRAM at 0x18000000 through remap entry 1, by lark_remap() from
     * IRAM. The bootloader sets the controller up on every boot but maps
     * it only on the way to the app. */
    movs    r0, #LARK_REMAP_PSRAM
    ldr     r1, =LARK_PSRAM_BASE
    movs    r2, #0
    bl      lark_remap

    ldr     r0, =_databegin             @ .data (PSRAM) from flash
    ldr     r1, =_dataend
    ldr     r2, =_datacopy
    bl      area_copy

    ldr     r0, =_iedata
    ldr     r1, =_iend
    movs    r2, #0
    bl      area_fill
    ldr     r0, =_bssbegin
    ldr     r1, =_bssend
    movs    r2, #0
    bl      area_fill
    ldr     r0, =stackbegin
    ldr     r1, =stackend
    ldr     r2, =0xdeadbeef
    bl      area_fill
    ldr     r0, =irqstackbegin          @ below our current sp: nothing used yet
    ldr     r1, =irqstackend
    ldr     r2, =0xdeadbeef
    bl      area_fill

    /* MSP for exceptions, PSP for threads */
    ldr     r0, =stackend
    msr     psp, r0
    movs    r0, #2
    msr     control, r0
    isb
    b       main

/* area_copy(dst, dst_end, src): word copy, no stack used */
    .type area_copy, function
area_copy:
    cmp     r1, r0
    ldrhi   r3, [r2], #4
    strhi   r3, [r0], #4
    bhi     area_copy
    bx      lr

/* area_fill(start, end, value): word fill, no stack used */
    .type area_fill, function
area_fill:
    cmp     r1, r0
    strhi   r2, [r0], #4
    bhi     area_fill
    bx      lr
