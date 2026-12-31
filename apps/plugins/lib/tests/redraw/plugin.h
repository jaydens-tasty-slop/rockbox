/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the loop of the screens uses of plugin.h, for a player with keys */
#ifndef TEST_REDRAW_PLUGIN_H
#define TEST_REDRAW_PLUGIN_H

#include "events.h"
#include "../shapes/plugin.h"
#undef HAVE_TOUCHSCREEN
#undef LCD_WIDTH
#undef LCD_HEIGHT
#define LCD_WIDTH 240
#define LCD_HEIGHT 240

#define TIME_AFTER(a, b)  ((long)((b) - (a)) < 0)
#define TIME_BEFORE(a, b) TIME_AFTER(b, a)

enum { BUTTON_NONE };

struct loop_api {
    volatile long *current_tick;
    void (*lcd_set_viewport)(struct viewport *viewport);
    void (*lcd_setfont)(int font);
    void (*lcd_update)(void);
    void (*lcd_update_rect)(int x, int y, int width, int height);
    void (*yield)(void);
    void (*reset_poweroff_timer)(void);
    void (*button_queue_post)(long id, intptr_t data);
    bool (*add_event)(unsigned short id,
                      void (*handler)(unsigned short id, void *data));
    void (*remove_event)(unsigned short id,
                         void (*handler)(unsigned short id, void *data));
};
extern const struct loop_api loop_api;
#define rb (&loop_api)

#endif
