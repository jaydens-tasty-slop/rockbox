/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef IRQ_YP3_H
#define IRQ_YP3_H

#include <stdint.h>
#include "mmio-sl6801.h"

/* Platform interrupt n is vector 16 + n in the RAM vector table. */
extern uint32_t __vectors_arm[];

static inline void yp3_irq_install(unsigned irq, void (*handler)(void))
{
    __vectors_arm[16u + irq] = (uint32_t)(uintptr_t)handler | 1u;
    __asm__ volatile("dsb\n\tisb" ::: "memory");
}

/* Not from a datasheet (there is no documentation): the lines were worked
 * out on the hardware and from the SoC's behaviour; the names are ours.
 * The SL6806's are Y4-F-0028's unless another fact is named. */

/* ---- Interrupt lines (platform interrupt numbers) ---------------------- */
#define CENTER_IRQ         3u       /* GPIO2 pad interrupt: the centre key
                                     * (the SL6806 polls it) */
#define ADC_IRQ            20u      /* general-purpose ADC */
#define BT_IRQ             26u      /* Bluetooth baseband */
#if SL6801_CHIP == 6806
#define AUD_IRQ            30u      /* audio block (Y4-F-0130) */
#define SD_IRQ             45       /* SD host (Y4-F-0058); not used: polled */
#define LCDC_IRQ           74       /* panel controller (Y4-F-0026) */
#endif
#define USB_IRQ            41       /* USB controller */
#define USB_DMA_IRQ        42       /* USB controller's DMA engine */
/* Spare software-pended line for the Bluetooth scheduler. The SL6801 routes
 * no source to line 56; on the SL6806 56 is the write watch's, and nothing
 * in stock or the ROM touches 33 (Y4-F-0175). */
#if SL6801_CHIP == 6806
#define BT_SCHED_IRQ       33u
#else
#define BT_SCHED_IRQ       56u
#endif
#define DMA_CH_IRQ(ch)     (60 + (ch))   /* DMA channel ch */

/* ---- Priorities ---------------------------------------------------------
 * One byte per line, upper bits significant, lower value = more urgent.
 * Every NVIC line (and SysTick) reads priority 0xf0 at run time, 4 bits
 * implemented: a line preempts nothing unless its driver raises it. From
 * most to least urgent:
 *
 *   SL6801                       SL6806
 *                                AUD_IRQ          AUD_IRQ_PRIO
 *   BT_IRQ                       BT_IRQ           BT_IRQ_PRIO
 *   DMA channels 2, 3 (audio)                     YP3_AUDIO_DMA_PRIO
 *                                DMA channel 0,
 *                                LCDC_IRQ         LCD_DMA_PRIO
 *   BT_SCHED_IRQ                 BT_SCHED_IRQ     BT_SCHED_PRIO
 *   USB_IRQ, USB_DMA_IRQ         the same         USB_IRQ_PRIO
 *   ADC_IRQ, CENTER_IRQ, SysTick,                 the default
 *   DMA channel 0 (the panel)    ADC_IRQ, SysTick
 *
 * The values, with their reasons: */
#if SL6801_CHIP == 6806
/* The audio block's own transfers, in both directions (Y4-F-0130) */
#define AUD_IRQ_PRIO       0x20u
/* The panel's DMA channel and its controller's line: beside the YP3's audio
 * DMA */
#define LCD_DMA_PRIO       0x80u
#endif
/* Bluetooth baseband (IRQ 26): preempts the scheduler below. */
#define BT_IRQ_PRIO        0x70u
/* The audio DMA channels restart one period per interrupt and the DAC/ADC
 * FIFOs last only ~145 us after it: above the tick (its tasks ran ~150 us
 * from XIP at 64 MHz: one-sample slips), USB and the Bluetooth scheduler;
 * below the Bluetooth baseband. */
#define YP3_AUDIO_DMA_PRIO 0x80u
/* Bluetooth scheduler line: below the baseband, but above USB and SysTick
 * (which the stack's media path runs from), so neither preempts it. */
#define BT_SCHED_PRIO      0xa0u
/* Both USB lines (the DMA and controller handlers never preempt each
 * other): above the lines left at the default, SysTick and the centre
 * key. */
#define USB_IRQ_PRIO       0xc0u
/* SysTick and the centre key (reads back as 0xf0, the default). */
#define YP3_PRIO_LOWEST    0xffu

/* NVIC enable, disable, clear pending, priority (0 most urgent) of one
 * interrupt; inlined for callers in SRAM */
#define IRQ_INLINE static inline __attribute__((always_inline))
IRQ_INLINE void yp3_irq_enable(unsigned irq)
{
    REG(NVIC_ISER(irq)) = NVIC_BIT(irq);
}
IRQ_INLINE void yp3_irq_disable(unsigned irq)
{
    REG(NVIC_ICER(irq)) = NVIC_BIT(irq);
}
IRQ_INLINE void yp3_irq_clear(unsigned irq)
{
    REG(NVIC_ICPR(irq)) = NVIC_BIT(irq);
}
IRQ_INLINE void yp3_irq_pend(unsigned irq)
{
    REG(NVIC_ISPR(irq)) = NVIC_BIT(irq);
}
IRQ_INLINE void yp3_irq_priority(unsigned irq, uint8_t prio)
{
    REG8(NVIC_IPR(irq)) = prio;
}

#endif
