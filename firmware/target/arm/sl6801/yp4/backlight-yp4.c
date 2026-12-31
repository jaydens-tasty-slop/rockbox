/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6806 backlight: the board's PWM channel and pin (YP4, M7: channel 0;
 * D30: channel 3). The channel's registers: sl6801.h. */
#include "config.h"
#include "system.h"
#include "backlight.h"
#include "backlight-target.h"
#ifdef YP3_DEV
#include <stdlib.h>
#include "devlog.h"
#endif
#include "sl6801.h"
#include "mmio-sl6801.h"
#include "board-sl6806.h"
#include "recovery-yp3.h"
#include "model-yp4.h"
#include <stdbool.h>
#include <stdint.h>

#define PWM_CH          (sl6806_board.backlight_pwm)
#define PWM_PERIOD      48000u          /* about 500 Hz at 24 MHz (Y4-F-0027) */
#define PWM_PER_PERCENT (PWM_PERIOD / 100u)
#define POLL_MAX        10000u

#define PWM_OPEN_DUTY   24000u          /* Y4-F-0094 */

/* The light off at its pin, a low output (D30: Y4-F-0215), whatever the
 * PWM does: before a parked player resets, as what of the PWM outlives the
 * reset is not known. For interrupt and fault context too. */
void sl6806_backlight_dark(void)
{
    if (!sl6806_other_model())
        ((void (*)(uint32_t))ROM_PIN_CONFIG)(
            (sl6806_board.backlight_pad & ~0x7ffu) | PAD_OUT_LOW);
}

static int duty_pct = DEFAULT_BRIGHTNESS_SETTING * 10;
static bool lit;

#ifdef YP3_DEV
/* TODO(cleanup): dev runs keep the panel dark unless the run config has
 * "lit"; with "panelbl" (1..10) no duty goes above that level */
static unsigned dev_limit(unsigned percent)
{
    char v[4];
    if (!dev_config("lit", v, sizeof v))
        return 0;
    if (dev_config("panelbl", v, sizeof v)) {
        unsigned cap = (unsigned)atoi(v) * 10u;
        if (percent > cap)
            percent = cap;
    }
    return percent;
}
#endif

/* Duty write (Y4-F-0094): wait for +0x00 bit 28 = 0, then
 * period << 16 | duty, only when duty <= period. */
static void set_duty_raw(uint32_t duty)
{
    if (duty > PWM_PERIOD)
        return;
    for (uint32_t i = 0; i < POLL_MAX; ++i)
        if (!(REG(PWM_CONTROL(PWM_CH)) & PWM_CTRL_BUSY)) {
            REG(PWM_COMPARE(PWM_CH)) = (PWM_PERIOD << 16) | duty;
            return;
        }
}

static void set_duty(unsigned percent)
{
    if (yp4_lcd_failed())
        percent = 0;        /* no light on a panel that did not take its set-up */
#ifdef YP3_DEV
    percent = dev_limit(percent);
#endif
    set_duty_raw(percent * PWM_PER_PERCENT);
}

bool backlight_hw_init(void)
{
    bool pad = !yp4_lcd_failed();
#ifdef YP3_DEV
    /* TODO(cleanup): until the light is proven on hardware, a duty of 0
     * may not be dark: only "lit" runs connect the pin */
    char v[4];
    if (sl6806_board.backlight_unproven && !dev_config("lit", v, sizeof v))
        pad = false;
#endif
    /* TODO(yp4): the pad registers directly */
    if (pad)
        ((void (*)(uint32_t))ROM_PIN_CONFIG)(sl6806_board.backlight_pad);
    if (!sl6801_clock_gate_enable(CLK_GATE_ID_PWM))
        return false;
    REG(CLK_SEL_27) = (REG(CLK_SEL_27) & ~CLK_SEL_27_SOURCE) | CLK_SEL_ENABLE;
    REG(PWM_CONTROL(PWM_CH)) = PWM_CTRL_BIT6;
    REG(PWM_CONTROL(PWM_CH)) |= PWM_CTRL_ENABLE | PWM_CTRL_BIT5 | 0xfu;
    lit = true;
    /* open duty, then the level at once (Y4-F-0094) */
#ifdef YP3_DEV
    set_duty(PWM_OPEN_DUTY / PWM_PER_PERCENT);
#else
    set_duty_raw(PWM_OPEN_DUTY);
#endif
    set_duty(duty_pct);
    return true;
}

void backlight_hw_on(void)
{
#ifdef HAVE_LCD_ENABLE
    lcd_awake();
#endif
    lit = true;
    set_duty(duty_pct);
}

void backlight_hw_off(void)
{
    if (sl6806_other_model())
        return;                 /* its PWM was never set up */
    lit = false;
    set_duty(0);
}

void backlight_hw_brightness(int brightness)
{
    duty_pct = brightness * 10;
    if (lit)
        set_duty(duty_pct);
}

#ifdef HAVE_BUTTON_LIGHT
/* M7: the keypad light (Y4-F-0185, Y4-F-0193): an output from
 * start (board-m7.c), high lights it. Rockbox's button light timeout
 * replaces stock's option (off, with the backlight, kept on). */
void buttonlight_hw_on(void)
{
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(PIN_DESC(PAD_KEY_LIGHT, PAD_OUT_HIGH));
}

void buttonlight_hw_off(void)
{
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(PIN_DESC(PAD_KEY_LIGHT, PAD_OUT_LOW));
}
#endif
