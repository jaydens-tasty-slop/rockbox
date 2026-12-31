/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A while after its light the display goes off itself. A picture drawn then
 * is work for nobody. When the display is wanted again it first gets the
 * framebuffer, then its light: in between the screen is drawn. */
#include "ui_internal.h"

#ifdef HAVE_LCD_ENABLE
#define LONGEST_DRAW (HZ / 4)   /* the light doesn't wait longer */

static bool late;               /* the framebuffer has an old screen */
static bool light_waits;
static struct semaphore drawn;

/* The display is on, in the backlight's thread: its light comes on after
 * this */
static void before_light(unsigned short id, void *data)
{
    (void)id;
    (void)data;
    /* A touch that only wakes the display never shows as a button. Without
     * one it was a new song, if those light it, or else the user somehow. */
    if (rb->button_status() != BUTTON_NONE ||
        !rb->global_settings->caption_backlight)
        ui_key_woke_display();
    if (!late)
        return;
    light_waits = true;
    rb->button_queue_post(BUTTON_NONE, 0);      /* ends the loop's wait */
    rb->semaphore_wait(&drawn, LONGEST_DRAW);
    light_waits = false;
}

void ui_dark_init(void)
{
    late = light_waits = false;
    rb->semaphore_init(&drawn, 1, 0);
    rb->add_event(LCD_EVENT_ACTIVATION, before_light);
}

void ui_dark_exit(void)
{
    rb->remove_event(LCD_EVENT_ACTIVATION, before_light);
}

bool ui_is_dark(void)
{
    return !rb->lcd_active();
}

void ui_dark_draw_later(void)
{
    late = true;
}

bool ui_dark_drawing_is_late(void)
{
    return late;
}

void ui_dark_drawn(void)
{
    late = false;
    if (light_waits)
        rb->semaphore_release(&drawn);
}
#endif
