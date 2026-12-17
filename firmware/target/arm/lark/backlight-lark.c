/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Backlight on a pin with a PWM function (the board's pad PIN_BACKLIGHT,
 * its channel LARK_BACKLIGHT_PWM in its config), driven by PWM while
 * on (one period of MAX_BRIGHTNESS_SETTING clocks, the duty being the
 * brightness), and as a plain low output while off.
 */
#include "config.h"
#include "system.h"
#include "backlight-target.h"
#include "lcd.h"
#include "gpio-lark.h"

#define PIN_MODE_PWM  0x3032        /* the PWM function 0x32, pad 0x30: L-F-0030 */

static int brightness = DEFAULT_BRIGHTNESS_SETTING;
static bool lit;

static void pwm_start(void)
{
    LARK_PWM_CTL(LARK_BACKLIGHT_PWM) = 0;
    LARK_PWM_CTL(LARK_BACKLIGHT_PWM) = LARK_PWM_CTL_HIGH;
    LARK_PWM_PERIOD(LARK_BACKLIGHT_PWM) = MAX_BRIGHTNESS_SETTING;
    LARK_PWM_DUTY(LARK_BACKLIGHT_PWM) = brightness;
    LARK_PWM_CTL(LARK_BACKLIGHT_PWM) |= LARK_PWM_CTL_START;
    lark_pin_mode(LARK_PAD_BACKLIGHT, PIN_BACKLIGHT, PIN_MODE_PWM);
}

bool backlight_hw_init(void)
{
    lark_module_start(LARK_MODULE_PWM);
    LARK_PWM_CLK(LARK_BACKLIGHT_PWM) = 0;
    backlight_hw_on();
    return true;
}

void backlight_hw_on(void)
{
    lcd_enable(true);   /* wakes the panel if lcd_sleep() put it to sleep */
    lcd_wait_shown();
    lit = true;
    pwm_start();
}

void backlight_hw_off(void)
{
    lit = false;
    lark_gpio_output(LARK_PAD_BACKLIGHT, PIN_BACKLIGHT, false);
    LARK_PWM_CTL(LARK_BACKLIGHT_PWM) = 0;
}

void backlight_hw_brightness(int level)
{
    brightness = level;
    if (lit)
        pwm_start();
}
