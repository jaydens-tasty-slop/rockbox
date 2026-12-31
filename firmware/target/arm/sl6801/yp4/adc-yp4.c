/* SPDX-License-Identifier: GPL-2.0-or-later */
/* YP4 ADC (0x40096000, IRQ 20): the two key ladders, channels 0 and 9
 * (Y4-F-0029). The controller is the SL6801's (Y4-F-0028), so its set-up
 * is the YP3's. TODO(yp4): the battery. */
#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "system.h"
#include "adc.h"
#include "adc-yp3.h"
#include "irq-yp3.h"
#include "mmio-sl6801.h"
#include "sl6801.h"
#include "board-sl6806.h"

#if SL6801_CHIP == 6806

/* The key pads, opened at cfg 0x000 (Y4-F-0029). */
#define KEY_PAD_CFG     0x000u

static bool adc_ok;

static bool is_key_channel(unsigned ch)
{
    return ch == YP4_ADC_KEY_CH0 ||
           (ch == YP4_ADC_KEY_CH1 && !sl6806_board.no_adc9);
}

void adc_init(void)
{
    static bool attempted;
    if (attempted)
        return;
    attempted = true;
    if (!sl6801_clock_gate_enable(CLK_GATE_ID_ADC))
        return;
    sl6801_udelay(ADC_GATE_SETTLE_US);
    REG(ADC_CTRL) = ADC_CTRL_INIT;
    REG(ADC_RUN) = 0u;
    REG(ADC_REG_0C) = 0u;
    REG(ADC_MODE0) = 0u;
    REG(ADC_MODE1) = 0u;
    for (unsigned ch = 0; ch < ADC_CHANNELS; ch++) {
        bool key = is_key_channel(ch);
        if (key)
            REG(ADC_CTRL) |= 1u << ch;
        REG(ADC_CH_CONFIG(ch)) = key ? ADC_KEY_CONFIG : 0u;
    }
    sl6801_udelay(ADC_SETTLE_US);
    REG(ADC_RUN) = ADC_RUN_VALUE;
    yp3_irq_install(ADC_IRQ, yp3_adc_irq);
    yp3_irq_enable(ADC_IRQ);
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(PIN_DESC(PAD_ADC0, KEY_PAD_CFG));
    if (!sl6806_board.no_adc9)
        ((void (*)(uint32_t))ROM_PIN_CONFIG)(
            PIN_DESC(SL6806_ADC9_PIN, KEY_PAD_CFG));
    adc_ok = true;
}

bool yp3_adc_ready(void)
{
    return adc_ok;
}

unsigned short adc_read(int channel)
{
    if (!adc_ok || channel < 0 || channel >= (int)ADC_CHANNELS)
        return 0xffffu;
    return (unsigned short)REG(ADC_CH_SAMPLE(channel));
}

/* No conversion consumer: retire the interrupt by writing the status back. */
void yp3_adc_irq(void)
{
    uint32_t status0 = REG(ADC_STATUS0);
    uint32_t status1 = REG(ADC_STATUS1);
    REG(ADC_STATUS0) = status0;
    REG(ADC_STATUS1) = status1;
}

#endif
