/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "touch.h"

#ifdef GBN_TOUCH
#include "display.h"
#include "board.h"
#include "lib/touch_edges.h"
#include "lib/xlcd.h"

enum { KEY_BACK, KEY_MENU, KEY_TOOLS, KEY_FORWARD, KEYS };

static const int key_buttons[KEYS] = {
    [KEY_BACK] = GBN_BUTTON_RETREAT,
    [KEY_MENU] = GBN_BUTTON_MENU,
    [KEY_TOOLS] = GBN_BUTTON_CONTEXT,
    [KEY_FORWARD] = GBN_BUTTON_ADVANCE,
};

#define KEY_W (LCD_WIDTH / KEYS)
#define KEYS_Y (LCD_HEIGHT - TOUCH_KEYS_H)

void
draw_touch_keys (void)
{
    static const char *const names[KEYS] = {
        [KEY_MENU] = "Menu", [KEY_TOOLS] = "Tools"
    };
    const int middle = KEYS_Y + TOUCH_KEYS_H / 2;
    const int arrow = TOUCH_KEYS_H / 5;
    int key;

    rb->lcd_set_drawmode (DRMODE_SOLID);
    for (key = 0; key < KEYS; ++key)
    {
        const int left = key * KEY_W;
        const int center = left + KEY_W / 2;

        rb->lcd_set_foreground (BOARD_COLOR);
        rb->lcd_fillrect (left + 2, KEYS_Y + 3, KEY_W - 4, TOUCH_KEYS_H - 5);
        rb->lcd_set_foreground (LINE_COLOR);
        rb->lcd_set_background (BOARD_COLOR);
        if (names[key])
        {
            int w, h;
            rb->lcd_getstringsize (names[key], &w, &h);
            rb->lcd_putsxy (center - w / 2, middle - h / 2, names[key]);
        }
        else
        {
            const int point = key == KEY_BACK ? -arrow : arrow;
            xlcd_filltriangle (center + point, middle,
                               center - point / 2, middle - arrow,
                               center - point / 2, middle + arrow);
        }
    }
}

static int
tapped (int x, int y)
{
    unsigned short pos;

    if (y >= KEYS_Y)
    {
        return key_buttons[min (x / KEY_W, KEYS - 1)];
    }

    pos = pos_at_pixel (x, y);
    if (pos == INVALID_POS)
    {
        return BUTTON_NONE;
    }
    if (pos == cursor_pos)
    {
        return GBN_BUTTON_PLAY;
    }
    cursor_pos = pos;
    draw_screen_display ();
    return BUTTON_NONE;
}

int
touch_button (int btn)
{
    static struct touch_edges edges;
    static bool dragged;
    struct gesture_event g;
    bool landed;
    bool gesture = touch_edges_feed (&edges, btn, &g, &landed);

    if (landed)
    {
        dragged = false;
    }
    if (!gesture)
    {
        return BUTTON_NONE;
    }

    switch (g.id)
    {
    case GESTURE_DRAGSTART:
        dragged = true;
        touch_edges_drag_start (&edges, &g);
        return BUTTON_NONE;

    case GESTURE_TAP:
    case GESTURE_RELEASE:
        touch_edges_up (&edges);
        if (!dragged)
        {
            return tapped (g.ox, g.oy);
        }
        switch (touch_edges_release (&edges, &g))
        {
        case TOUCH_EDGE_HOME:
            return BUTTON_PAD_HOME;
        case TOUCH_EDGE_BACK:
            return GBN_BUTTON_MENU;
        default:
            return BUTTON_NONE;
        }

    default:
        return BUTTON_NONE;
    }
}
#endif
