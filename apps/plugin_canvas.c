/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin_canvas.h"
#include "lcd.h"
#include "font.h"

static bool active;
static int paused;          /* the core's screens that are open */
static bool list_shown;     /* the plugin shows a list, on the panel */
static bool border_stale;   /* they left something around the canvas */
static unsigned border_color;

static void show(bool on)
{
    struct screen *display = &screens[SCREEN_MAIN];

    lcd_set_canvas(on);
    display->lcdwidth = on ? PLUGIN_CANVAS_WIDTH : LCD_WIDTH;
    display->lcdheight = on ? PLUGIN_CANVAS_HEIGHT : LCD_HEIGHT;
    display->clear_display = on || list_shown ? plugin_canvas_clear
                                              : lcd_clear_display;
    display->update = on ? plugin_canvas_update : lcd_update;
    display->update_rect = on ? plugin_canvas_update_rect : lcd_update_rect;
    display->update_viewport = on ? plugin_canvas_update_viewport
                                  : lcd_update_viewport;
    display->update_viewport_rect = on ? plugin_canvas_update_viewport_rect
                                       : lcd_update_viewport_rect;
}

/* The same, and the plugin's colours stay */
static void change(bool on)
{
    int mode = lcd_get_drawmode();
    unsigned foreground = lcd_get_foreground();
    unsigned background = lcd_get_background();

    show(on);
    lcd_set_drawinfo(mode, foreground, background);
}

void plugin_canvas_begin(void)
{
    unsigned foreground = lcd_get_foreground();
    unsigned background = lcd_get_background();

    active = true;
    paused = 0;
    list_shown = false;
    border_stale = true;
    border_color = LCD_BLACK;
    show(true);
    lcd_set_viewport(NULL);
    lcd_set_drawinfo(DRMODE_SOLID, foreground, background);
}

void plugin_canvas_end(void)
{
    list_shown = false;
    if (active)
        show(false);
    active = false;
}

void plugin_canvas_pause(void)
{
    if (active && !paused++)
        show(false);
}

void plugin_canvas_resume(void)
{
    if (active && !--paused)
    {
        show(!list_shown);
        border_stale = true;
    }
}

void plugin_canvas_list(void)
{
    if (active && !paused && !list_shown)
    {
        list_shown = true;
        change(false);
    }
}

static void clear_border(void)
{
    static const struct { short x, y, width, height; } sides[] = {
        { 0, 0, LCD_WIDTH, PLUGIN_CANVAS_Y },
        { 0, PLUGIN_CANVAS_Y + PLUGIN_CANVAS_HEIGHT, LCD_WIDTH,
          LCD_HEIGHT - PLUGIN_CANVAS_Y - PLUGIN_CANVAS_HEIGHT },
        { 0, PLUGIN_CANVAS_Y, PLUGIN_CANVAS_X, PLUGIN_CANVAS_HEIGHT },
        { PLUGIN_CANVAS_X + PLUGIN_CANVAS_WIDTH, PLUGIN_CANVAS_Y,
          LCD_WIDTH - PLUGIN_CANVAS_X - PLUGIN_CANVAS_WIDTH,
          PLUGIN_CANVAS_HEIGHT },
    };
    struct viewport panel = {
        .width = LCD_WIDTH, .height = LCD_HEIGHT, .font = FONT_SYSFIXED,
        .drawmode = DRMODE_SOLID, .buffer = &lcd_framebuffer_default,
        .fg_pattern = border_color, .bg_pattern = border_color,
    };
    struct viewport *last = lcd_set_viewport_ex(&panel, 0);

    for (unsigned i = 0; i < ARRAYLEN(sides); i++)
        lcd_fillrect(sides[i].x, sides[i].y, sides[i].width, sides[i].height);
    lcd_set_viewport_ex(last, 0);
}

/* A plugin that clears its screen clears what is around it */
void plugin_canvas_clear(void)
{
    if (list_shown && !paused)      /* no list any more */
    {
        list_shown = false;
        change(true);
        border_stale = true;
    }
    lcd_clear_display();
    if (lcd_canvas_is_on() && border_color != lcd_get_background())
    {
        border_color = lcd_get_background();
        border_stale = true;
    }
}

void plugin_canvas_update(void)
{
    if (!lcd_canvas_is_on())
        lcd_update();
    else
        plugin_canvas_update_rect(0, 0, PLUGIN_CANVAS_WIDTH,
                                  PLUGIN_CANVAS_HEIGHT);
}

void plugin_canvas_update_rect(int x, int y, int width, int height)
{
    if (!lcd_canvas_is_on())
        lcd_update_rect(x, y, width, height);
    else if (border_stale)
    {
        border_stale = false;
        clear_border();
        lcd_update();
    }
    else
        lcd_update_rect(x + PLUGIN_CANVAS_X, y + PLUGIN_CANVAS_Y,
                        width, height);
}

void plugin_canvas_update_viewport(void)
{
    if (border_stale)
        plugin_canvas_update();
    else
        lcd_update_viewport();
}

void plugin_canvas_update_viewport_rect(int x, int y, int width, int height)
{
    if (border_stale)
        plugin_canvas_update();
    else
        lcd_update_viewport_rect(x, y, width, height);
}
