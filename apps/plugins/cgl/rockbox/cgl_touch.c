#include "cgl_touch.h"

#ifdef HAVE_ONSCREEN_PAD
#include "../../lib/pad_game.h"
#include "../../lib/pad_keys.h"
#include "../../lib/touch_edges.h"
#include "../../lib/ui/ui.h"
#include "../lib/cglp.h"

/* The menu button's row above the picture. A finger may miss it by a little:
 * its target is larger. */
#define MENU_ROW 36
#define MENU_TARGET 48

static bool has_pad;

bool cgl_touch_begin(bool uses_directions)
{
    has_pad = uses_directions;
    if (!has_pad)
        return true;
    if (!pad_game_begin(ONSCREEN_PAD_CANVAS_H))
        return false;
    pad_full_ui_begin();
    return true;
}

void cgl_touch_end(void)
{
    pad_game_end();
}

int cgl_touch_rows(int *top)
{
    *top = has_pad ? 0 : MENU_ROW;
    return has_pad ? ONSCREEN_PAD_CANVAS_H : LCD_HEIGHT - MENU_ROW;
}

/* ---- the pad ---- */

static enum cgl_touch_result read_pad(void)
{
    int button = rb->button_get(false); /* also draws the pad's pressed keys */
    unsigned held = rb->onscreen_pad_held();    /* Power as Start */

    if (rb->default_event_handler(button) == SYS_USB_CONNECTED)
        return CGL_TOUCH_USB;
    if (held & OSP_START)
        return CGL_TOUCH_MENU;
    if (held & OSP_QUIT)
        return CGL_TOUCH_LEAVE;
    setButtonState(held & OSP_LEFT, held & OSP_RIGHT, held & OSP_UP,
                   held & OSP_DOWN, held & OSP_B, held & OSP_A);
    return CGL_TOUCH_PLAY;
}

/* ---- the whole panel as the button ---- */

static struct touch_edges edges;
static bool on_menu_button;         /* where the finger landed */

static const struct rect menu_button = {
    LCD_WIDTH - MENU_ROW, 0, MENU_ROW, MENU_ROW
};

static void draw_menu_button(struct rect part)
{
    struct rect r = menu_button;

    ui_fill(part, 0x000000);
    ui_circle(r.x + r.w / 2, r.y + r.h / 2, MENU_ROW / 2 - 3,
              ui_colors.surface_high);
    ui_icon(rect_centered(r, 20, 20), UI_ICON_MORE, ui_colors.text);
}

static bool in_menu_target(int x, int y)
{
    return x >= LCD_WIDTH - MENU_TARGET && y < MENU_TARGET;
}

/* What a finished touch asks for; playing is the finger's being down */
static enum cgl_touch_result finger_lifted(const struct gesture_event *g)
{
#ifdef HAVE_TOUCH_GESTURES
    switch (touch_edges_release(&edges, g)) {
    case TOUCH_EDGE_HOME:       /* it never throws a running game away */
    case TOUCH_EDGE_BACK:
        return CGL_TOUCH_MENU;
    default:
        break;
    }
#endif
    return on_menu_button && in_menu_target(g->x, g->y) ? CGL_TOUCH_MENU
                                                        : CGL_TOUCH_PLAY;
}

static enum cgl_touch_result feed_touch(long button, bool *pressed)
{
    struct gesture_event g;
    bool landed;
    bool gesture = touch_edges_feed(&edges, button, &g, &landed);

    if (landed) {
        on_menu_button = in_menu_target(edges.x, edges.y);
        *pressed = !on_menu_button;
    }
    if (!gesture)
        return CGL_TOUCH_PLAY;
    switch (g.id) {
#ifdef HAVE_TOUCH_GESTURES
    case GESTURE_DRAGSTART:
        touch_edges_drag_start(&edges, &g);
        return CGL_TOUCH_PLAY;
#endif
    case GESTURE_TAP:
    case GESTURE_RELEASE:
        touch_edges_up(&edges);
        return finger_lifted(&g);
    default:
        return CGL_TOUCH_PLAY;
    }
}

static enum cgl_touch_result read_panel(void)
{
    /* a tap that starts and ends between two frames is still a press */
    bool pressed = false;
    int button;

    while ((button = rb->button_get(false)) != BUTTON_NONE) {
        if (button & BUTTON_TOUCHSCREEN && !IS_SYSEVENT(button)) {
            enum cgl_touch_result result = feed_touch(button, &pressed);
            if (result != CGL_TOUCH_PLAY)
                return result;
        } else if (is_menu_key(button)) {
            if (!(button & (BUTTON_REL | BUTTON_REPEAT)))
                return CGL_TOUCH_MENU;
        } else if (rb->default_event_handler(button) == SYS_USB_CONNECTED)
            return CGL_TOUCH_USB;
    }
    if (edges.down && !on_menu_button)
        pressed = true;
    setButtonState(false, false, false, false, false, pressed);
    return CGL_TOUCH_PLAY;
}

/* ---- */

void cgl_touch_play_begin(void)
{
    if (has_pad)
        pad_full_ui_end();
    rb->touchscreen_set_mode(TOUCHSCREEN_POINT);
    rb->lcd_set_background(LCD_BLACK);
    rb->lcd_clear_display();
    if (!has_pad)
        ui_draw_once(menu_button, draw_menu_button);
    rb->lcd_update();
    touch_edges_reset(&edges);
}

void cgl_touch_play_end(void)
{
    if (has_pad)
        pad_full_ui_begin();
}

enum cgl_touch_result cgl_touch_read(void)
{
    return has_pad ? read_pad() : read_panel();
}

#endif /* HAVE_ONSCREEN_PAD */
