/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The D30's card and headphone detects (Y4-F-0216): inputs with a
 * pull-up. Nothing acts on them: this target has no card hotswap, and
 * the headphone pin's level with a plug in is not measured. Dev builds log
 * their changes, debounced: read every 20 ms, low after 25 equal reads,
 * high after 8 (Y4-F-0216). */
#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "sl6801.h"
#include "mmio-sl6801.h"
#include "gpio-yp3.h"
#include "dev-yp3.h"
#include "board-sl6806.h"

#ifdef YP3_DEV
/* TODO(cleanup): gone once the headphone pin's polarity is known */
#define SCAN_TICKS      (HZ / 50)
#define LOW_READS       25
#define HIGH_READS      8

static struct detect {
    const char *name;
    uint32_t pad;
    bool low;
    uint8_t reads;              /* in a row against `low` */
} detects[] = {
    { "card (0 = in)", PIN_DESC(PAD_CARD_DETECT, PAD_IN_PULLUP), false, 0 },
    { "headphone (polarity unproven)",
      PIN_DESC(PAD_HP_DETECT, PAD_IN_PULLUP), false, 0 },
};

static void detect_tick(void)
{
    static uint8_t ticks;
    if (++ticks < SCAN_TICKS)
        return;
    ticks = 0;
    for (unsigned i = 0; i < ARRAYLEN(detects); i++) {
        struct detect *d = &detects[i];
        bool low = !(REG(YP3_PIN_INPUT(d->pad)) & YP3_PIN_BIT(d->pad));
        if (low == d->low) {
            d->reads = 0;
        } else if (++d->reads >= (low ? LOW_READS : HIGH_READS)) {
            d->low = low;
            d->reads = 0;
            dev_log("detect: %s pin reads %d", d->name, !low);
        }
    }
}
#endif

void d30_keys_init(void)
{
#ifdef YP3_DEV
    for (unsigned i = 0; i < ARRAYLEN(detects); i++)
        ((void (*)(uint32_t))ROM_PIN_CONFIG)(detects[i].pad);
    dev_log("detect: both start as 1; changes follow");
    tick_add_task(detect_tick);
#endif
    d30_touch_init();
}
