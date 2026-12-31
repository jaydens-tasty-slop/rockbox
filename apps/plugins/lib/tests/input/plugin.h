/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What ui_input.c uses of plugin.h, for a player with five keys, or with
 * Menu and Back beside them and a game controller (TEST_SEVEN_KEYS) */
#ifndef TEST_INPUT_PLUGIN_H
#define TEST_INPUT_PLUGIN_H

#include "../shapes/plugin.h"
#undef HAVE_TOUCHSCREEN

#define YP3_PAD 1
#define CONFIG_KEYPAD YP3_PAD
#define TIME_AFTER(a, b)  ((long)((b) - (a)) < 0)
#define TIME_BEFORE(a, b) TIME_AFTER(b, a)

enum {
    BUTTON_NONE = 0, BUTTON_SELECT = 1, BUTTON_UP = 2, BUTTON_DOWN = 4,
    BUTTON_LEFT = 8, BUTTON_RIGHT = 16, BUTTON_REL = 0x100,
    BUTTON_REPEAT = 0x200, SYS_EVENT = 0x1000,
    SYS_USB_CONNECTED = SYS_EVENT | 1, SYS_POWEROFF = SYS_EVENT | 2,
    SYS_REBOOT = SYS_EVENT | 3, SYS_BATTERY_UPDATE = SYS_EVENT | 4,
    SYS_CHARGER_CONNECTED = SYS_EVENT | 5, SYS_PHONE_UNPLUGGED = SYS_EVENT | 6,
    SYS_BT_VOLUME = SYS_EVENT | 7, SYS_SPLASH = SYS_EVENT | 8
};
#define SYS_BT_VOLUME SYS_BT_VOLUME     /* a macro in the core */
#ifdef TEST_SEVEN_KEYS
#define BUTTON_MENU     0x20
#define BUTTON_BACK     0x40
#define HAVE_PAD_BUTTONS
enum {
    BUTTON_PAD_A = 0x10000, BUTTON_PAD_B = 0x20000, BUTTON_PAD_X = 0x40000,
    BUTTON_PAD_L1 = 0x80000, BUTTON_PAD_R1 = 0x100000,
    BUTTON_PAD_MENU = 0x200000, BUTTON_PAD_HOME = 0x400000,
    BUTTON_PAD_UP = BUTTON_UP, BUTTON_PAD_DOWN = BUTTON_DOWN,
    BUTTON_PAD_LEFT = BUTTON_LEFT, BUTTON_PAD_RIGHT = BUTTON_RIGHT
};
#endif
#define IS_SYSEVENT(button) ((button) & SYS_EVENT)
enum { CONTEXT_STD };

struct input_api {
    volatile long *current_tick;
    int (*button_queue_count)(void);
    long (*button_get)(bool block);
    long (*button_get_w_tmo)(int ticks);
    int (*button_status)(void);
    void (*button_clear_queue)(void);
    int (*get_action)(int context, int timeout);
    long (*default_event_handler_ex)(long event, void (*before)(void *),
                                     void *parameter);
    void (*splash)(int ticks, const char *text);
    unsigned (*sleep)(unsigned ticks);
};
extern const struct input_api input_api;
#define rb (&input_api)

#endif
