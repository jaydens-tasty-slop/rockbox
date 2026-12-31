/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Buttons: Up/Down on the ADC ladder, Left/Right on GPIO3.12 (probed with
 * two pin configurations), centre key via a PMU event signalled on GPIO2.2
 * (IRQ3). The YP3-V: Up, centre and the volume keys on channel 1, Down,
 * Left and Right on channel 0, the PMU key its side Power. The YP3-T28M
 * (its own build): Vol+ and Vol- on the ladder, Power as the centre key,
 * nothing on GPIO3.12 (F-0245). The scan runs from the kernel tick, one
 * bounded phase per tick. */
#include <stdbool.h>
#include <stdint.h>

#include "system.h"
#include "button.h"
#include "kernel.h"
#include "button-target.h"
#include "adc.h"
#include "adc-yp3.h"
#include "gpio-yp3.h"
#include "irq-yp3.h"
#include "pmu-yp3.h"
#include "dev-yp3.h"
#include "mmio-sl6801.h"
#include "board-yp3.h"
#ifdef HAVE_TOUCHSCREEN
#include "touch-yp3.h"
#endif

#define SETTLE_TICKS      1000u   /* 1 ms of the 1 MHz counter */

/* A key ladder on an ADC channel (12-bit sample; idle reads high): a sample
 * below `below` and at or above the previous band's gives `buttons`. */
struct ladder_band {
    uint16_t below;
    uint16_t buttons;
};

#ifdef YP3_VARIANT_T28M
/* YP3-T28M (F-0245, band edges from stock firmware): Vol+ below 0x390,
 * Vol- below 0xc90; 0xd00..0xf3f is where the YP3's idle level sits
 * (F-0049). No level measured on this board. */
static const struct ladder_band ladder_t28m[] = {
    {0x390, BUTTON_VOL_UP}, {0xc90, BUTTON_VOL_DOWN},
};
#else
/* YP3: Up and Down; Left/Right are on GPIO3.12. 0xd00..0xf50 is a level
 * of unverified meaning (an SD detect?), not a button. */
static const struct ladder_band ladder_yp3[] = {
    {0x5c0, BUTTON_DOWN}, {0xc90, BUTTON_UP},
};
/* YP3-S (band edges from stock firmware; levels measured: Left 0x01c,
 * Right 0x446, Down 0x7a7, Up 0x999, idle 0xff0). Left pulls the ladder
 * to the floor, so Up+Left reads as Left (0x02a); the Home chord is
 * Up+Right instead (0x392; Down+Right 0x33e reads the same), split off
 * the bottom of Right's band and reported as the Home code the keymaps
 * use (Up+Left on the other boards). */
static const struct ladder_band ladder_yp3s[] = {
    {0x150, BUTTON_LEFT}, {0x250, 0}, {0x3ec, BUTTON_UP | BUTTON_LEFT},
    {0x5a0, BUTTON_RIGHT}, {0x850, BUTTON_DOWN}, {0xb90, BUTTON_UP},
};
/* YP3-A (band edges from stock firmware; levels measured: Right 0x001,
 * Left 0x3a3, Up 0x7de..0x820, Down 0xaa2, idle 0xff4). Up+Left has a
 * level of its own, 0x2f2..0x313 (Home), split off the bottom of Left's
 * band; Down+Left (0x354..0x392) reads as Left, chords with Right as Right. */
static const struct ladder_band ladder_yp3a[] = {
    {0x050, BUTTON_RIGHT}, {0x250, 0}, {0x330, BUTTON_UP | BUTTON_LEFT},
    {0x410, BUTTON_LEFT}, {0x6a0, 0}, {0x860, BUTTON_UP}, {0x900, 0},
    {0xb10, BUTTON_DOWN},
};
/* YP3-V, stock firmware's bands (F-0258; measured: Vol+ 0x032, Vol- 0x404,
 * Up 0x9a9, centre 0xd5d, idle 0xfff). Its Down, Left and Right are on
 * channel 0 (not measured). Up+Left is a real chord here: two ladders. */
static const struct ladder_band ladder_yp3v[] = {
    {0x300, BUTTON_VOL_UP}, {0x890, BUTTON_VOL_DOWN}, {0xc00, BUTTON_UP},
    {0xf50, BUTTON_SELECT},
};
static const struct ladder_band ladder_yp3v_ch0[] = {
    {0x590, BUTTON_DOWN}, {0x690, 0}, {0x900, BUTTON_RIGHT},
    {0xc90, BUTTON_LEFT},
};
/* YP3-C, a clip player without Up and Down (F-0318; levels: M 0x037, Vol+
 * 0x516, Vol- 0x810, Left 0xabb, Right 0xd74, idle 0xfff). M reports as
 * BUTTON_POWER, which the keymap's screens cancel on. Stock firmware's band
 * for Right ends at 0xd90, 27 counts above its level: wider here, nothing
 * else is up there. */
static const struct ladder_band ladder_yp3c[] = {
    {0x250, BUTTON_POWER}, {0x380, 0}, {0x700, BUTTON_VOL_UP},
    {0x900, BUTTON_VOL_DOWN}, {0xb90, BUTTON_LEFT}, {0xe00, BUTTON_RIGHT},
};
/* YP3-A2, stock firmware's bands (F-0326) but for Up's end, 0xa50 there,
 * 57 counts above its level (measured: Right 0x053, Left 0x3fa, Up 0xa17,
 * Down 0xbeb, idle 0xfff). Up+Left (Home) is split off Left's band: about
 * 0x378 by the levels, not measured; on the YP3-A the same sum was up to 34
 * counts low. */
static const struct ladder_band ladder_yp3a2[] = {
    {0x200, BUTTON_RIGHT}, {0x300, BUTTON_LEFT}, {0x3b8, BUTTON_UP | BUTTON_LEFT},
    {0x5a0, BUTTON_LEFT}, {0xb00, BUTTON_UP}, {0xd00, BUTTON_DOWN},
};
#endif

/* Left/Right on GPIO3.12 (YP3 only): */
#ifdef YP3_VARIANT_T28M
#define NO_GPIO_KEYS()    true      /* GPIO3.12 not set or read (F-0245) */
#else
#define NO_GPIO_KEYS()    (yp3_board() != YP3_BOARD_YP3)
#endif
#define GPIO_LR_NONE      0x00u
#define GPIO_LR_LEFT      0x42u
#define GPIO_LR_RIGHT     0x43u

/* Debounce: a new state is accepted on the DEBOUNCE_SCANS-th consecutive
 * scan that sees it (the first sighting counts 1). */
#define DEBOUNCE_SCANS    2u

/* Centre-key interrupt pad GPIO2.2 (registers in gpio-yp3.h). */
#define GPIO2_IRQ_PAD     GPIO_IRQ_PAD(GPIO_CENTER_KEY_BANK)
#define GPIO2_IRQ_MASK    GPIO_IRQ_MASK(GPIO_CENTER_KEY_BANK)
#define GPIO2_IRQ_PENDING GPIO_IRQ_PENDING(GPIO_CENTER_KEY_BANK)
#define GPIO2_BIT         (1u << GPIO_CENTER_KEY_PIN)
/* GPIO2.2's field in GPIO2_IRQ_PAD: set to 3 before every rearm
 * (probably the trigger type; unconfirmed). */
#define IRQ_PAD_FIELD     (0xfu << (4u * GPIO_CENTER_KEY_PIN))
#define IRQ_PAD_CENTER    (0x3u << (4u * GPIO_CENTER_KEY_PIN))
#define MUX_FIELD         0xfu         /* one GPIO_MUX field */

#ifdef YP3_VARIANT_T28M
/* The T28M's Power key (the PMU key, F-0245) sends BUTTON_BACK alone: the
 * keymaps (action.c) and the games match whole button codes, and Power
 * with Back would match neither Back's entries nor Power's. So Power is
 * Back (Cancel; held: Home at the first repeat, then power-off through
 * POWEROFF_BUTTON) and the keymap's keylock on BUTTON_POWER is lost. */
#define CENTER_BUTTON     BUTTON_BACK
#endif

/* Unpress if the IRQ path has not seen a release: poll every 100 ms. */
#define CENTER_POLL_TICKS (HZ / 10)

/* The scan runs every tick: from XIP it took ~190 us a tick (2% of the
 * CPU, always) */
#define KEYS_ICODE __attribute__((section(".icode")))

static bool buttons_ready;
static uint32_t stable_buttons, pending_buttons;
static uint8_t pending_count, scan_phase, gpio_id;
static uint32_t ladder_buttons;
static uint64_t settle_started;
static volatile uint32_t published_buttons;
static volatile uint32_t center_buttons;

static volatile bool center_ready;
static volatile bool center_pending;
#define CENTER_TAP_TICKS  2u
static uint8_t center_tap;        /* ticks left of a latched tap */


#define LADDER(t) (t), sizeof(t) / sizeof((t)[0])
KEYS_ICODE static uint32_t ladder_band_buttons(uint32_t raw,
                                               const struct ladder_band *t,
                                               unsigned n)
{
    for (unsigned i = 0; i < n; ++i)
        if (raw < t[i].below)
            return t[i].buttons;
    return 0;
}

KEYS_ICODE static uint32_t ladder_decode(uint32_t raw)
{
#ifdef YP3_VARIANT_T28M
    return ladder_band_buttons(raw, LADDER(ladder_t28m));
#else
    switch (yp3_board()) {
    case YP3_BOARD_YP3S: return ladder_band_buttons(raw, LADDER(ladder_yp3s));
    case YP3_BOARD_YP3A: return ladder_band_buttons(raw, LADDER(ladder_yp3a));
    case YP3_BOARD_YP3V:
        return ladder_band_buttons(raw, LADDER(ladder_yp3v)) |
               ladder_band_buttons(REG(ADC_KEY2_SAMPLE) & 0xfffu,
                                   LADDER(ladder_yp3v_ch0));
    case YP3_BOARD_YP3C: return ladder_band_buttons(raw, LADDER(ladder_yp3c));
    case YP3_BOARD_YP3A2: return ladder_band_buttons(raw, LADDER(ladder_yp3a2));
    default:             return ladder_band_buttons(raw, LADDER(ladder_yp3));
    }
#endif
}

/* Centre key (GPIO2.2): pin mux, IRQ pad and mask, clearing a stale
 * pending. */
static bool center_rearm(void)
{
    int oldlevel = disable_irq_save();
    bool armed = false;
    const uint32_t shift = GPIO_MUX_SHIFT(GPIO_CENTER_KEY_PIN);
    uint32_t value = REG(GPIO_MUX(GPIO_CENTER_KEY_BANK, GPIO_CENTER_KEY_PIN));

    /* Each write is read back; a field that did not take fails the rearm. */
    REG(GPIO_MUX(GPIO_CENTER_KEY_BANK, GPIO_CENTER_KEY_PIN)) =
        (value & ~(MUX_FIELD << shift)) | MUX_CENTER_KEY_IRQ << shift;
    if ((REG(GPIO_MUX(GPIO_CENTER_KEY_BANK, GPIO_CENTER_KEY_PIN)) &
         (MUX_FIELD << shift)) == MUX_CENTER_KEY_IRQ << shift) {
        value = REG(GPIO2_IRQ_PAD);
        REG(GPIO2_IRQ_PAD) = (value & ~IRQ_PAD_FIELD) | IRQ_PAD_CENTER;
        if ((REG(GPIO2_IRQ_PAD) & IRQ_PAD_FIELD) == IRQ_PAD_CENTER) {
            REG(GPIO2_IRQ_PENDING) = GPIO2_BIT;
            value = REG(GPIO2_IRQ_MASK);
            REG(GPIO2_IRQ_MASK) = value | GPIO2_BIT;
            armed = (REG(GPIO2_IRQ_MASK) & GPIO2_BIT) != 0u;
        }
    }
    restore_irq(oldlevel);
    return armed;
}

/* PMU error: stop the centre key and release it. */
static void center_disable(void)
{
    int oldlevel = disable_irq_save();
    uint32_t value = REG(GPIO2_IRQ_MASK);
    REG(GPIO2_IRQ_MASK) = value & ~GPIO2_BIT;
    yp3_irq_disable(CENTER_IRQ);
    center_ready = false;
    center_pending = false;
    restore_irq(oldlevel);
    center_buttons = 0;
}

#ifdef YP3_DEV
/* Dead keys: the last raw PMU[0x31] reads, and whether the PMU's long-press
 * flag came since the last press (a real hold gets it after ~1 s, a key
 * left down by a lost release never does). TODO(cleanup): drop with the
 * other "keys:" logging once found. */
static uint8_t pmu31_raw[8];
static long pmu31_tick[8];
static unsigned pmu31_n;
static bool center_long_seen;
#endif

/* PMU[0x30] events (charger in/out, charge full) for power-yp3.c. */
volatile uint8_t yp3_pmu_events30;

/* PMU status bytes, the key events first, each read and then at once
 * acknowledged (written back), one bridge command per tick: waiting for
 * the bridge inside the tick held the audio DMA off for up to ~19 ms (an
 * audible gap on every Select press). The write-back clears the bits it
 * carries, also one that latched again after the read (write-1-to-clear).
 * With all reads before all
 * write-backs that window was three ticks: a release, then a quick
 * press+release inside it, lost the second release, the next pass read
 * the press alone and Select stayed down (every other key a chord that
 * maps to nothing: dead keys until Select is pressed again). */
static const uint8_t event_regs[3] = {
    PMU_REG_EVENT31, PMU_REG_EVENT30, PMU_REG_EVENT4A
};
#define EVENT_KEYS      0u      /* event_values[] of PMU_REG_EVENT31 */
#define EVENT_CHARGER   1u      /* event_values[] of PMU_REG_EVENT30 */
/* Then the power status, for the centre key's level (PMU2A_KEY_DOWN):
 * after its long-press flag (~1 s) the PMU latches no release, and a
 * held Select stayed down for good (dead keys after Select+Up). */
#define EVENT_STATUS    (2u * ARRAYLEN(event_regs))
#define EVENT_STEPS     (EVENT_STATUS + 1u)
#define EVENT_TICKS_MAX 4u      /* per command (the waiting version allowed
                                   32 ms) */
static uint8_t event_values[ARRAYLEN(event_regs)];
static uint8_t event_status;
static uint8_t event_step;      /* commands started; 0 = none in flight */
static uint8_t event_ticks;

static bool event_start(void)
{
    unsigned i = event_step / 2u;
    bool write = event_step & 1u;       /* even steps read, odd ones ack */
    event_ticks = 0;
    if (event_step == EVENT_STATUS) {
        if (!yp3_pmu_async_start(PMU_REG_POWER_STATUS, false, 0))
            return false;
    } else if (!yp3_pmu_async_start(event_regs[i], write, event_values[i])) {
        return false;
    }
    event_step++;
    return true;
}

/* Collect the command in flight and start the next: 1 = all done,
 * 0 = still running, -1 = failed. */
static int event_advance(void)
{
    uint8_t value;
    int done = yp3_pmu_async_done(&value);
    if (done == 0)
        return ++event_ticks > EVENT_TICKS_MAX ? -1 : 0;
    if (done < 0)
        return -1;
    if (event_step - 1u == EVENT_STATUS)
        event_status = value;
    else if (!((event_step - 1u) & 1u)) /* an event read finished */
        event_values[(event_step - 1u) / 2u] = value;
    if (event_step == EVENT_STEPS)
        return 1;
    return event_start() ? 0 : -1;
}

/* Decode the key events from 0x31 (all three bytes read and acknowledged)
 * and the key level from the power status. */
static void center_decode(void)
{
#ifdef YP3_VARIANT_T28M
    int pmu_key = CENTER_BUTTON;
#else
    /* The YP3-V's PMU key is a side Power key: its centre is on the ladder */
    int pmu_key = yp3_board() == YP3_BOARD_YP3V ? BUTTON_POWER : BUTTON_SELECT;
#endif
    uint8_t keys = event_values[EVENT_KEYS];
    yp3_pmu_events30 |= event_values[EVENT_CHARGER];
#ifdef YP3_DEV
    if (keys) {
        pmu31_raw[pmu31_n % ARRAYLEN(pmu31_raw)] = keys;
        pmu31_tick[pmu31_n % ARRAYLEN(pmu31_raw)] = current_tick;
        pmu31_n++;
    }
    if (keys & PMU31_KEY_PRESS)
        center_long_seen = false;
    if (keys & PMU31_KEY_LONG)
        center_long_seen = true;
#endif
    if ((keys & (PMU31_KEY_PRESS | PMU31_KEY_RELEASE))
        == (PMU31_KEY_PRESS | PMU31_KEY_RELEASE) && !center_buttons) {
        /* A tap shorter than one read: report it down for two ticks
         * (button_read() takes a state only when two ticks in a row return
         * it), or the button tick never sees it (a "dead" Select). */
        center_buttons = pmu_key;
        center_tap = CENTER_TAP_TICKS;
    } else if (keys & PMU31_KEY_RELEASE) {
        center_buttons = 0;
    } else if (keys & PMU31_KEY_PRESS) {
        center_buttons = pmu_key;
    } else if (center_buttons && !center_tap &&
               !(event_status & PMU2A_KEY_DOWN)) {
        center_buttons = 0;     /* up, with no release latched */
    }
    /* The PMU's own long-press flag (PMU31_KEY_LONG) came after about a
     * second, so games that hold Select powered off: center_tick() times
     * the hold itself instead. */
}

/* Centre (power) key held this long: clean Rockbox shutdown, handled by
 * default_event_handler() in the UI thread. Off while a plugin runs. The
 * T28M's Power key powers off through button.c (POWEROFF_BUTTON) instead. */
#define POWER_HOLD_TICKS  (3 * HZ)
#ifdef YP3_VARIANT_T28M
static bool power_hold_enabled = false;
#else
static bool power_hold_enabled = true;
static bool in_plugin;      /* plugin.c: the hold is off while one runs */
#endif

void button_set_power_hold(bool enable)
{
#ifndef YP3_VARIANT_T28M
    in_plugin = !enable;
#endif
    /* The YP3-V's PMU key is a side Power key no game holds: its hold stays
     * on in plugins, a way out of those whose exit chord (Select+Up) its
     * keys can't press, Select and Up sharing one ladder there */
    power_hold_enabled = enable || yp3_board() == YP3_BOARD_YP3V;
}

#ifndef YP3_VARIANT_T28M
/* The YP3-C while a plugin runs: Vol+ and Vol- are the Up and Down it lacks;
 * M is Select+Up, the chord that opens the games' menus, some after half a
 * second, and held for longer it is Up+Left, Home. A key held from before the
 * plugin stays what it was; one held past its end is let go there. */
#define M_HOME_TICKS      (3 * HZ / 2)
static __attribute__((noinline)) int yp3c_plugin_keys(int btn) /* in flash */
{
    static unsigned m_ticks;
    static bool as_plugin;
    const int own = BUTTON_VOL_UP | BUTTON_VOL_DOWN | BUTTON_POWER;

    if (!(btn & own)) {
        as_plugin = in_plugin;
        m_ticks = 0;
        return btn;
    }
    if (!as_plugin)
        return btn;
    if (!in_plugin)
        return btn & ~own;
    if (btn & BUTTON_VOL_UP)
        btn |= BUTTON_UP;
    if (btn & BUTTON_VOL_DOWN)
        btn |= BUTTON_DOWN;
    if (btn & BUTTON_POWER)
        btn |= m_ticks < M_HOME_TICKS ? (m_ticks++, BUTTON_SELECT | BUTTON_UP)
                                      : BUTTON_UP | BUTTON_LEFT;
    return btn & ~own;
}
#endif

/* Called from button_read_device() on the tick: service a PMU key event
 * flagged by the IRQ over the next ticks. A PMU lock held elsewhere
 * retries on the next tick. */
static void center_tick(void)
{
    static unsigned held_ticks, power_ticks;
    static bool power_sent;
    if (!center_ready)
        return;
    if (center_tap && !--center_tap)
        center_buttons = 0;
    if (center_buttons && power_hold_enabled) {
        /* refused while another event waits: every tick tries again */
        if (!power_sent && ++power_ticks >= POWER_HOLD_TICKS)
            power_sent = button_queue_try_post(SYS_POWEROFF, 0);
    } else {
        power_ticks = 0;
        power_sent = false;
    }
    /* A lost key interrupt would leave a release unread and Select stuck
     * down, which blocks every other key. While Select is down, poll the
     * PMU every 100 ms as well. */
    if (center_buttons && !center_pending &&
        ++held_ticks >= CENTER_POLL_TICKS) {
        held_ticks = 0;
        center_pending = true;
    }
    if (!center_buttons)
        held_ticks = 0;
    if (event_step) {
        int done = event_advance();
        if (done == 0)
            return;
        event_step = 0;
        yp3_pmu_unlock();
        if (done > 0)
            center_decode();
        else
            center_disable();
        return;
    }
    if (!center_pending)
        return;
    center_pending = false;
    if (!yp3_pmu_try_lock()) {
        center_pending = true;
        return;
    }
    /* Rearm before the reads, not after the write-backs: an event during
     * the ~60 ms of commands then raises the IRQ again (another pass)
     * instead of being cleared with the pending flag. */
    if (!center_rearm() || !event_start()) {
        yp3_pmu_unlock();
        center_disable();
    }
}

static void center_irq(void)
{
    uint32_t value;
    if (!center_ready)
        return;
    if (!(REG(GPIO2_IRQ_PENDING) & GPIO2_BIT))
        return;
    /* Mask and acknowledge; the tick reads the PMU and rearms. The pending
     * bit is written twice (reason not known). */
    value = REG(GPIO2_IRQ_MASK);
    REG(GPIO2_IRQ_MASK) = value & ~GPIO2_BIT;
    REG(GPIO2_IRQ_PENDING) = GPIO2_BIT;
    REG(GPIO2_IRQ_PENDING) = GPIO2_BIT;
    center_pending = true;
}

/* Key events the PMU latched before the driver ran (the power-on press
 * and its release): acknowledge them unread, or the first pass reports a
 * Select before the UI is up. A key still held gives a lone release. */
static void center_drop_latched(void)
{
    uint8_t v;
    for (int i = 0; i < HZ / 10; i++) {
        if (yp3_pmu_try_lock()) {
            if (yp3_pmu_read(PMU_REG_EVENT31, PMU_POLLS, &v) && v)
                yp3_pmu_write(PMU_REG_EVENT31, v, PMU_POLLS);
            yp3_pmu_unlock();
            return;
        }
        sleep(1);
    }
}

static void center_init(void)
{
    center_drop_latched();
    int oldlevel = disable_irq_save();
    bool armed = center_rearm();
    if (armed) {
        yp3_irq_install(CENTER_IRQ, center_irq);
        yp3_irq_priority(CENTER_IRQ, YP3_PRIO_LOWEST);
        center_ready = true;
        center_pending = false;
    }
    restore_irq(oldlevel);
    if (armed)
        yp3_irq_enable(CENTER_IRQ);
}

KEYS_ICODE static uint32_t map_scan(void)
{
    uint32_t v = ladder_buttons;
    if (gpio_id == GPIO_LR_LEFT) v |= BUTTON_LEFT;
    if (gpio_id == GPIO_LR_RIGHT) v |= BUTTON_RIGHT;
    return v;
}

#ifdef YP3_DEV
static uint32_t scans_finished;
#endif

/* A new state is accepted once seen on DEBOUNCE_SCANS consecutive scans. */
KEYS_ICODE static void finish_scan(void)
{
    uint32_t candidate = map_scan();
    if (candidate == stable_buttons) {
        pending_buttons = candidate;
        pending_count = 0;
    } else if (candidate == pending_buttons) {
        if (pending_count < DEBOUNCE_SCANS)
            ++pending_count;
        if (pending_count >= DEBOUNCE_SCANS) {
            stable_buttons = candidate;
            pending_count = 0;
        }
    } else {
        pending_buttons = candidate;
        pending_count = 1u;
    }
    published_buttons = stable_buttons;
    scan_phase = 0;
#ifdef YP3_DEV
    scans_finished++;
#endif
}

/* ADC failure: release any directional key (the centre key is independent). */
KEYS_ICODE static void discard_scan(void)
{
    stable_buttons = 0;
    pending_buttons = 0;
    pending_count = 0;
    ladder_buttons = gpio_id = 0;
    scan_phase = 0;
    published_buttons = 0;
}

KEYS_ICODE static void scan_tick(void)
{
    uint64_t now;
    if (!buttons_ready)
        return;
    if (!yp3_adc_ready()) {
        discard_scan();
        return;
    }
    switch (scan_phase) {
    case 0:
        ladder_buttons = ladder_decode(REG(ADC_KEY_SAMPLE));
        if (NO_GPIO_KEYS()) {           /* no keys on GPIO3.12 */
            finish_scan();
            break;
        }
        yp3_pin_config(PIN_OWNER_KEYS, PIN_KEY_LR_PULLUP);
        if (!sl6801_counter64(&settle_started))
            return;
        scan_phase = 1;
        break;
    case 1:
        if (!sl6801_counter64(&now) || now - settle_started < SETTLE_TICKS)
            return;
        if (!(REG(PIN_KEY_LR_INPUT) & PIN_KEY_LR_BIT)) {
            gpio_id = GPIO_LR_RIGHT;    /* low with the pull-up */
            finish_scan();
            break;
        }
        yp3_pin_config(PIN_OWNER_KEYS, PIN_KEY_LR_PULLDOWN);
        if (!sl6801_counter64(&settle_started))
            return;
        scan_phase = 2;
        break;
    case 2:
        if (!sl6801_counter64(&now) || now - settle_started < SETTLE_TICKS)
            return;
        /* high with the pull-down */
        gpio_id = (REG(PIN_KEY_LR_INPUT) & PIN_KEY_LR_BIT) ? GPIO_LR_LEFT
                                                         : GPIO_LR_NONE;
        finish_scan();
        break;
    }
}

void button_init_device(void)
{
#ifdef HAVE_TOUCHSCREEN
    yp3_touch_init();
#endif
    adc_init();
    if (!yp3_adc_ready())
        return;
    buttons_ready = true;
    center_init();
}

#ifdef HAVE_BUTTON_DATA
KEYS_ICODE int button_read_device(int *data)
#else
KEYS_ICODE int button_read_device(void)
#endif
{
    /* Called from the tick: advance one bounded scan phase; settle time
     * elapses between ticks. */
    scan_tick();
    center_tick();
#ifdef YP3_DEV
    /* "Dead keys" hunt (user, after plugins and after USB storage): log
     * a key state held 5 s and a scan that stopped finishing.
     * TODO(cleanup): drop once found. */
    {
        static uint32_t last_state, same_ticks, last_scans, idle_ticks;
        uint32_t state = published_buttons | center_buttons;
        same_ticks = (state && state == last_state) ? same_ticks + 1 : 0;
        last_state = state;
        if (same_ticks == 5 * HZ)
            dev_log("keys: 0x%lx held 5 s (ladder %02lx gpio %02x raw %03lx "
                        "centre rdy %d pend %d)", (unsigned long)state,
                        (unsigned long)ladder_buttons, gpio_id,
                        (unsigned long)(REG(ADC_KEY_SAMPLE) & 0xfff),
                        center_ready, center_pending);
        /* Select down 1.5 s without the PMU's long-press flag (a real
         * hold has it after ~1 s): its release was lost. Logged before the
         * 3 s power hold, and while other keys are pressed. */
        static unsigned centre_ticks;
        centre_ticks = center_buttons ? centre_ticks + 1 : 0;
        if (centre_ticks == 3 * HZ / 2 && !center_long_seen) {
            unsigned n = pmu31_n;
#define P31(k) pmu31_raw[(n - (k)) % ARRAYLEN(pmu31_raw)], \
               pmu31_tick[(n - (k)) % ARRAYLEN(pmu31_raw)]
            dev_log("keys: centre down 1.5 s, no PMU long flag; pmu31 "
                        "%02x@%ld %02x@%ld %02x@%ld %02x@%ld now %ld",
                        P31(4), P31(3), P31(2), P31(1), current_tick);
#undef P31
        }
        idle_ticks = (scans_finished == last_scans) ? idle_ticks + 1 : 0;
        last_scans = scans_finished;
        if (idle_ticks == 2 * HZ)
            dev_log("keys: no scan for 2 s (ready %d adc %d phase %d)",
                        buttons_ready, yp3_adc_ready(), scan_phase);
    }
#endif
#ifdef YP3_VARIANT_T28M
    int buttons = (int)(published_buttons | center_buttons);
#ifdef YP3_DEV
    int dev = dev_held_buttons();
    if (dev & BUTTON_POWER)     /* a key script's P: the Power key, Back */
        dev = (dev & ~BUTTON_POWER) | CENTER_BUTTON;
    buttons |= dev;
#endif
    return buttons | yp3_touch_buttons(data);
#else
#ifdef YP3_DEV
    int btn = (int)(published_buttons | center_buttons) | dev_held_buttons();
#else
    int btn = (int)(published_buttons | center_buttons);
#endif
    if (in_plugin && yp3_board() == YP3_BOARD_YP3V)
        btn = yp3_plugin_keys(btn);
    else if (yp3_board() == YP3_BOARD_YP3C)
        btn = yp3c_plugin_keys(btn);
    return btn;
#endif
}

