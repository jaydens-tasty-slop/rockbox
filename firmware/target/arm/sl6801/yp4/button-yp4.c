/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6806 keys: the board's ADC ladders (board-sl6806.h; YP4: channels 0
 * and 9, Y4-F-0029; M7: channel 0, Y4-F-0109; D30: Y4-F-0115) and the centre (power) key
 * through the PMU (Y4-F-0030). Pin 39 is no key (Y4-F-0031). Scanned from
 * the kernel tick. */
#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "system.h"
#include "button.h"
#include "kernel.h"
#include "button-target.h"
#include "adc.h"
#include "adc-yp3.h"
#include "pmu-yp3.h"
#include "mmio-sl6801.h"
#include "sl6801.h"
#include "dev-yp3.h"
#include "board-sl6806.h"
#include "pcm-yp3.h"

#if SL6801_CHIP == 6806

/* The centre key: PMU[0x2a] bit 1 is its level on the YP3 (its events are
 * on 0x31, Y4-F-0030). TODO(yp4): confirm on the YP4. */
#define CENTER_STATUS_REG   PMU_REG_POWER_STATUS
#define CENTER_DOWN_BIT     PMU2A_KEY_DOWN
#ifdef BUTTON_SELECT
#define CENTER_BUTTON       BUTTON_SELECT
#else                               /* the D30's Power key (button-target.h) */
#define CENTER_BUTTON       BUTTON_BACK
#endif
#define CENTER_GAP_TICKS    2u
#define CENTER_TICKS_MAX    4u      /* per command */

#define DEBOUNCE_SCANS      2u

#ifdef HAVE_SELECT_POWER_KEY
#define POWER_HOLD_TICKS    (3 * HZ)
static bool power_hold_enabled = true;
static bool power_hold_taken;

void button_set_power_hold(bool enable)
{
    power_hold_enabled = enable;
}

bool button_power_hold_taken(void)
{
    bool taken = power_hold_taken;
    power_hold_taken = false;
    return taken;
}

static void power_hold_tick(bool down)
{
    static unsigned ticks;
    static bool sent;
    static bool from_plugin;    /* still held after one: it doesn't count */
    if (!power_hold_enabled)
        from_plugin = true;
    else if (!down)
        from_plugin = false;
    if (!down || from_plugin) {
        ticks = 0;
        sent = false;
    } else if (!sent && ++ticks >= POWER_HOLD_TICKS) {
        /* refused while one of the held key's repeats waits: every tick
         * tries again */
        power_hold_taken = true;
        sent = button_queue_try_post(SYS_POWEROFF, 0);
        if (!sent)
            power_hold_taken = false;
    }
}
#endif

#ifdef HAVE_GAME_KEYS
#define GAME_KEYS           (BUTTON_MENU | BUTTON_BACK | BUTTON_SELECT)
#define GAME_HOLD_TICKS     (7 * HZ / 10)
#define GAME_TAP_TICKS      (HZ / 10)   /* games that only poll see it too */
static bool game_keys_enabled;

void button_set_game_keys(bool enable)
{
    game_keys_enabled = enable;
}

static int game_keys(int buttons)
{
    static bool was_enabled;
    /* A key held as a game starts or ends does nothing until it is let go */
    static int ignored;
    static unsigned held, tap;      /* the centre: ticks down, ticks left */
    bool enabled = game_keys_enabled;

    if (enabled != was_enabled) {
        was_enabled = enabled;
        ignored = GAME_KEYS;
        held = tap = 0;
    }
    ignored &= buttons;
    buttons &= ~ignored;
    if (!enabled)
        return buttons;

    int keys = buttons & ~GAME_KEYS;
    if (buttons & BUTTON_MENU)
        keys |= BUTTON_PAD_A;
    if (buttons & BUTTON_BACK)
        keys |= BUTTON_PAD_B;
    if (buttons & BUTTON_SELECT) {
        tap = 0;
        if (held < GAME_HOLD_TICKS)
            held++;
        else
            keys |= BUTTON_PAD_MENU;
    } else {
        if (held && held < GAME_HOLD_TICKS)
            tap = GAME_TAP_TICKS;
        held = 0;
        if (tap) {
            tap--;
            keys |= BUTTON_SELECT;
        }
    }
    return keys;
}
#endif

static bool buttons_ready;
static uint32_t stable_buttons, pending_buttons;
static uint8_t pending_count;
static uint32_t center_buttons;
static bool center_busy;
static uint8_t center_ticks;

static uint32_t ladder_decode(uint32_t raw, const struct sl6806_band *t,
                              unsigned n)
{
    for (unsigned i = 0; i < n; ++i)
        if (raw < t[i].below)
            return t[i].buttons;
    return 0;
}

/* PMU status read, one bridge command per tick (no waiting in the tick). */
static void center_tick(void)
{
    uint8_t value;
    if (!center_busy) {
        if (++center_ticks < CENTER_GAP_TICKS || !yp3_pmu_try_lock())
            return;
        if (!yp3_pmu_async_start(CENTER_STATUS_REG, false, 0)) {
            yp3_pmu_unlock();
            return;
        }
        center_busy = true;
        center_ticks = 0;
        return;
    }
    int done = yp3_pmu_async_done(&value);
    if (done == 0 && ++center_ticks <= CENTER_TICKS_MAX)
        return;
    center_busy = false;
    center_ticks = 0;
    yp3_pmu_unlock();
    if (done > 0)
        center_buttons = (value & CENTER_DOWN_BIT) ? CENTER_BUTTON : 0;
}

#ifdef YP3_DEV
#include <stdlib.h>
#include <string.h>
#include "devlog.h"

/* TODO(cleanup): drivers.timing ("udelay=1"): sl6801_udelay(n) repeated to 1 s
 * for n from 1 us to 1 s, against the tick and the microsecond counter */
static void udelay_check(void)
{
    for (uint32_t n = 1; n <= 1000000u; n *= 10) {
        uint32_t reps = 1000000u / n;
        long t0 = current_tick;
        while (current_tick == t0)
            ;                           /* start on a tick edge */
        t0 = current_tick;
        uint32_t c0 = sl6801_us();
        for (uint32_t r = 0; r < reps; r++)
            sl6801_udelay(n);
        long t1 = current_tick;
        uint32_t c1 = sl6801_us();
        dev_log("udelay(%lu) x %lu: %ld ticks, counter %lu us",
                (unsigned long)n, (unsigned long)reps, t1 - t0,
                (unsigned long)(c1 - c0));
    }
}
#endif

void button_init_device(void)
{
    if (sl6806_board.keys_init)
        sl6806_board.keys_init();
    adc_init();
    if (!yp3_adc_ready())
        return;
#ifdef YP3_DEV
    char v[12];
    if (dev_config("udelay", v, sizeof v))
        udelay_check();
    if (dev_config("norstress", v, sizeof v)) {
        const char *d = strchr(v, ',');
        yp4_dev_nor_stress(atoi(v), d ? atoi(d + 1) : 6);
    }
    yp4_pcm_dev_tone();
#endif
    buttons_ready = true;
}

#ifdef HAVE_BUTTON_DATA
int button_read_device(int *data)
#else
int button_read_device(void)
#endif
{
    uint32_t candidate;
    if (!buttons_ready)
        return 0;
    center_tick();
    candidate = center_buttons;
    if (sl6806_board.keys_read)
        candidate |= sl6806_board.keys_read();
    if (sl6806_board.n_ladder0)
        candidate |= ladder_decode(adc_read(YP4_ADC_KEY_CH0) & 0xfff,
                                   sl6806_board.ladder0,
                                   sl6806_board.n_ladder0);
    if (sl6806_board.n_ladder9)
        candidate |= ladder_decode(adc_read(YP4_ADC_KEY_CH1) & 0xfff,
                                   sl6806_board.ladder9,
                                   sl6806_board.n_ladder9);
    if (candidate == stable_buttons) {
        pending_buttons = candidate;
        pending_count = 0;
    } else if (candidate == pending_buttons) {
        if (++pending_count >= DEBOUNCE_SCANS) {
            stable_buttons = candidate;
            pending_count = 0;
        }
    } else {
        pending_buttons = candidate;
        pending_count = 1u;
    }
    int buttons = (int)stable_buttons;
#ifdef YP3_DEV
    int held = dev_held_buttons();
#ifdef D30_SL6806
    if (held & BUTTON_POWER)    /* a key script's P: the Power key, Back */
        held = (held & ~BUTTON_POWER) | CENTER_BUTTON;
#endif
    buttons |= held;
#endif
#ifdef HAVE_SELECT_POWER_KEY
    power_hold_tick(buttons & CENTER_BUTTON);
#endif
#ifdef HAVE_GAME_KEYS
    buttons = game_keys(buttons);
#endif
#ifdef HAVE_TOUCHSCREEN
    buttons |= d30_touch_buttons(data);
#endif
    return buttons;
}

#endif
