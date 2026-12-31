/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "pages.h"
#include "reports.h"
#include "touchpad.h"
#include "lib/ui/ui_mirror.h"
#include "plugintexts/remote.h"

#define FLASH       (HZ / 6)    /* a button lights up when its key is used */
#define TICK_HZ     30

enum { ID_ACTIONS = 1, ID_PAGES = 100 };

/* In twelfths of the page: with keys a cross, as the keys lie; with touch
 * the most used one is the largest */
struct place { signed char x, y, w, h; };

struct action
{
    ui_text_id label;
    enum ui_icon icon;
    enum report_kind kind;
    uint16_t code;
    enum ui_event_type key;
    bool repeats;               /* while the key is held */
    struct place keys, touch;   /* w 0: not there */
};

#define ABOVE   { 4, 0, 4, 4 }
#define BELOW   { 4, 8, 4, 4 }
#define LEFT    { 0, 4, 4, 4 }
#define RIGHT   { 8, 4, 4, 4 }
#define MIDDLE  { 4, 4, 4, 4 }

#define NO_KEY  UI_ACTIVATE, false, { 0 }  /* on PAGE_MORE instead */

static const struct action slides[] = {
    { REMOTE_NEXT_SLIDE, UI_ICON_FORWARD, REPORT_KEY, KEY_PAGE_DOWN,
      UI_KEY_SELECT, false, MIDDLE, { 0, 0, 12, 5 } },
    { REMOTE_NEXT_SLIDE, UI_ICON_FORWARD, REPORT_KEY, KEY_PAGE_DOWN,
      UI_KEY_RIGHT, false, RIGHT, { 0 } },
    { REMOTE_PREVIOUS_SLIDE, UI_ICON_BACK, REPORT_KEY, KEY_PAGE_UP,
      UI_KEY_LEFT, false, LEFT, { 0, 5, 12, 3 } },
    { REMOTE_BLACK, UI_ICON_STOP, REPORT_KEY, KEY_B,
      UI_KEY_UP, false, ABOVE, { 0, 8, 3, 4 } },
    { REMOTE_WHITE, UI_ICON_LIGHT, REPORT_KEY, KEY_W, NO_KEY, { 3, 8, 3, 4 } },
    { REMOTE_START_SHOW, UI_ICON_PLAY, REPORT_KEY, KEY_F5,
      UI_KEY_DOWN, false, BELOW, { 6, 8, 3, 4 } },
    { REMOTE_END_SHOW, UI_ICON_CLOSE, REPORT_KEY, KEY_ESCAPE, NO_KEY,
      { 9, 8, 3, 4 } },
};

static const struct action media[] = {
    { REMOTE_PLAY, UI_ICON_PLAY, REPORT_MEDIA, MEDIA_PLAY_PAUSE,
      UI_KEY_SELECT, false, MIDDLE, { 0, 0, 12, 4 } },
    { REMOTE_PREVIOUS_TRACK, UI_ICON_PREVIOUS, REPORT_MEDIA, MEDIA_PREVIOUS,
      UI_KEY_LEFT, false, LEFT, { 0, 4, 6, 4 } },
    { REMOTE_NEXT_TRACK, UI_ICON_NEXT, REPORT_MEDIA, MEDIA_NEXT,
      UI_KEY_RIGHT, false, RIGHT, { 6, 4, 6, 4 } },
    { UI_STOP, UI_ICON_STOP, REPORT_MEDIA, MEDIA_STOP, NO_KEY, { 0, 8, 3, 4 } },
    { REMOTE_MUTE, UI_ICON_CLOSE, REPORT_MEDIA, MEDIA_MUTE, NO_KEY,
      { 3, 8, 3, 4 } },
    { REMOTE_VOLUME_DOWN, UI_ICON_MINUS, REPORT_MEDIA, MEDIA_VOLUME_DOWN,
      UI_KEY_DOWN, true, BELOW, { 6, 8, 3, 4 } },
    { REMOTE_VOLUME_UP, UI_ICON_PLUS, REPORT_MEDIA, MEDIA_VOLUME_UP,
      UI_KEY_UP, true, ABOVE, { 9, 8, 3, 4 } },
};

static const struct action keys[] = {
    { REMOTE_PAGE_UP, UI_ICON_UP, REPORT_KEY, KEY_PAGE_UP,
      UI_KEY_UP, true, ABOVE, { 0, 0, 12, 4 } },
    { REMOTE_PAGE_DOWN, UI_ICON_DOWN, REPORT_KEY, KEY_PAGE_DOWN,
      UI_KEY_DOWN, true, BELOW, { 0, 4, 12, 4 } },
    { REMOTE_ESCAPE, UI_ICON_CLOSE, REPORT_KEY, KEY_ESCAPE,
      UI_KEY_LEFT, false, LEFT, { 0, 8, 4, 4 } },
    { REMOTE_START_MENU, UI_ICON_FOLDER, REPORT_KEY, KEY_WINDOWS,
      UI_KEY_SELECT, false, MIDDLE, { 4, 8, 4, 4 } },
    { REMOTE_F10, UI_ICON_MORE, REPORT_KEY, KEY_F10,
      UI_KEY_RIGHT, false, RIGHT, { 8, 8, 4, 4 } },
};

#if !UI_TOUCH
static const struct action more[] = {
    { REMOTE_WHITE, UI_ICON_LIGHT, REPORT_KEY, KEY_W,
      UI_KEY_UP, false, ABOVE, { 0 } },
    { REMOTE_END_SHOW, UI_ICON_CLOSE, REPORT_KEY, KEY_ESCAPE,
      UI_KEY_DOWN, false, BELOW, { 0 } },
    { UI_STOP, UI_ICON_STOP, REPORT_MEDIA, MEDIA_STOP,
      UI_KEY_LEFT, false, LEFT, { 0 } },
    { REMOTE_MUTE, UI_ICON_CLOSE, REPORT_MEDIA, MEDIA_MUTE,
      UI_KEY_RIGHT, false, RIGHT, { 0 } },
    { REMOTE_RIGHT_CLICK, UI_ICON_MORE, REPORT_BUTTONS, MOUSE_RIGHT,
      UI_KEY_SELECT, false, MIDDLE, { 0 } },
};
#endif

static const ui_text_id page_names[PAGES] = {
    REMOTE_PAGE_SLIDES, REMOTE_PAGE_MEDIA, REMOTE_PAGE_MOUSE, REMOTE_PAGE_KEYS,
#if !UI_TOUCH
    REMOTE_PAGE_MORE,
#endif
};

static const struct
{
    const struct action *actions;
    int count;
} pages[PAGES] = {
    [PAGE_SLIDES] = { slides, ARRAYLEN(slides) },
    [PAGE_MEDIA] = { media, ARRAYLEN(media) },
    [PAGE_KEYS] = { keys, ARRAYLEN(keys) },
#if !UI_TOUCH
    [PAGE_MORE] = { more, ARRAYLEN(more) },
#endif
};

static enum page page;
static struct
{
    int action;                 /* -1: none */
    long until;
    struct rect area;
} flash = { .action = -1 };
static struct rect page_area;
/* Left acts when it is let go: held, it leaves, and that must not send a
 * slide back first. In a language read from the right it is Right that
 * leaves. */
static int waiting_action = -1;
static struct rect time_area;           /* of the slides */
static long started_at, shown_seconds;
static bool started;

/* ---- Drawing ---- */

static struct rect place_rect(const struct action *action)
{
    struct place p = UI_TOUCH ? action->touch : action->keys;
    int half = ui_metrics.gap / 2;
    struct rect r = {
        page_area.x + page_area.w * p.x / 12,
        page_area.y + page_area.h * p.y / 12,
        page_area.w * p.w / 12, page_area.h * p.h / 12,
    };

    return p.w == 0 ? (struct rect) { 0 } : rect_inset(r, half, half);
}

static void draw_action(int index)
{
    const struct action *action = &pages[page].actions[index];
    struct rect r = place_rect(action);
    bool lit = flash.action == index;
    ui_color ink = lit ? ui_colors.on_accent : ui_colors.text;
    int side = MIN(r.h / 2, ui_metrics.icon * (r.h > r.w / 2 ? 2 : 1));

    if (rect_is_empty(r))
        return;
#if UI_TOUCH
    ui_target(r, ID_ACTIONS + index);
    lit |= ui_is_pressed(ID_ACTIONS + index);
#endif
    if (!ui_visible(r))
        return;
    ui_fill_round(r, ui_metrics.radius,
                  lit ? ui_colors.accent : ui_colors.surface);
    r = rect_centered(r, r.w, MIN(r.h, side + ui_metrics.text));
    ui_icon(rect_cut_top(&r, side), action->icon, ink);
    ui_text(r, ui_tr(action->label), lit ? ink : ui_colors.text_dim, UI_CENTER);
}

/* ---- How long the slides have been going ---- */

static long seconds_so_far(void)
{
    return started ? (*rb->current_tick - started_at) / HZ : 0;
}

static const char *time_text(void)
{
    static char text[40];
    char time[16];
    long seconds = seconds_so_far();

    rb->snprintf(time, sizeof(time), "%ld:%02ld", seconds / 60, seconds % 60);
    ui_format(text, sizeof(text), UI_TOUCH ? "{1}" : ui_tr(REMOTE_SLIDES_TIME),
              time);
    shown_seconds = seconds;
    return text;
}

/* From the first slide on; Start begins again */
static void note_time(const struct action *action)
{
    if (page != PAGE_SLIDES || (started && action->code != KEY_F5))
        return;
    started = true;
    started_at = *rb->current_tick;
}

static void draw_header(struct rect *area)
{
    struct rect top = *area;

    if (UI_TOUCH)
        ui_header(area, remote_host_name(), false);
    else
        ui_header(area, page == PAGE_SLIDES ? time_text()
                                            : ui_tr(page_names[page]), false);
    time_area = top;
    time_area.h -= area->h;
#if UI_TOUCH
    if (page == PAGE_SLIDES)
    {
        time_area = rect_cut_top(area, ui_metrics.text);
        ui_text(time_area, time_text(), ui_colors.text_dim, UI_CENTER);
    }
#endif
}

static void remote_draw(void)
{
    struct rect area = ui_screen_area();
    bool mirrored;

    draw_header(&area);
#if UI_TOUCH
    const char *names[PAGES];

    ui_tr_all(names, page_names, PAGES);
    ui_segments(ui_cut_buttons(&area), names, PAGES,
                page, ID_PAGES);
    rect_cut_bottom(&area, ui_metrics.gap);
#else
    ui_key_hint(&area, ui_tr(REMOTE_NEXT_PAGE), NULL);
#endif
    page_area = area;
    /* as the keys and a mouse's buttons lie, in every language */
    mirrored = ui_mirror_pause();
    if (page == PAGE_MOUSE)
        touchpad_draw(area);
    for (int i = 0; i < pages[page].count; i++)
        draw_action(i);
    ui_mirror_resume(mirrored);
}

/* ---- Use ---- */

static void light_up(int index)
{
    if (flash.action >= 0)
        ui_redraw_rect(flash.area);
    flash.action = index;
    flash.until = *rb->current_tick + FLASH;
    flash.area = place_rect(&pages[page].actions[index]);
    ui_redraw_rect(flash.area);
}

static void do_action(int index)
{
    const struct action *action = &pages[page].actions[index];

    reports_tap(action->kind, action->code);
    note_time(action);
    ui_log("action %s", ui_tr(action->label));
    light_up(index);
}

static void show_page(enum page new_page)
{
    touchpad_release();
    page = new_page;
    waiting_action = -1;
    flash.action = -1;
    ui_log("page %s", ui_tr(page_names[page]));
    ui_redraw();
}

static bool is_key(enum ui_event_type type)
{
    return type >= UI_KEY_UP && type <= UI_KEY_SELECT;
}

static void leaving_key_let_go(void)
{
#if !UI_TOUCH
    int index = waiting_action;
    int button = ui_mirrored ? BUTTON_RIGHT : BUTTON_LEFT;

    if (index < 0 || (rb->button_status() & button))
        return;
    waiting_action = -1;
    do_action(index);
#endif
}

static bool action_key(const struct ui_event *event)
{
    for (int i = 0; i < pages[page].count; i++)
    {
        const struct action *action = &pages[page].actions[i];
        if (action->key != event->type)
            continue;
        if (event->type == ui_backward_key() && !UI_TOUCH)
        {
            waiting_action = event->repeat == 0 ? i : -1;
            return event->repeat == 0;
        }
        if (event->repeat == 0 || (action->repeats && !reports_waiting()))
            do_action(i);
        return event->repeat == 0 || action->repeats;
    }
    return false;               /* the leaving key, held */
}

static bool remote_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_SELECT_LONG)
        show_page((page + 1) % PAGES);
    else if (event->type == UI_ACTIVATE && event->target >= ID_PAGES
             && event->target < ID_PAGES + PAGES)
        show_page(event->target - ID_PAGES);
    else if (event->type == UI_ACTIVATE && event->target >= ID_ACTIONS
             && event->target < ID_ACTIONS + pages[page].count)
        do_action(event->target - ID_ACTIONS);
    else if (page == PAGE_MOUSE)
        return touchpad_event(event);
    else
        return is_key(event->type) && action_key(event);
    return true;
}

static void remote_tick(void)
{
    if (flash.action >= 0 && TIME_AFTER(*rb->current_tick, flash.until))
    {
        flash.action = -1;
        ui_redraw_rect(flash.area);
    }
    leaving_key_let_go();
    if (page == PAGE_MOUSE)
        touchpad_tick();
    if (page == PAGE_SLIDES && seconds_so_far() != shown_seconds)
        ui_redraw_rect(time_area);
}

static bool remote_owns_drag(int x, int y)
{
    return page == PAGE_MOUSE && touchpad_contains(x, y);
}

static void remote_enter(void)
{
    flash.action = waiting_action = -1;
    touchpad_release();
}

const struct ui_screen remote_screen = {
    .name = "remote", .enter = remote_enter, .draw = remote_draw,
    .event = remote_event, .owns_drag = remote_owns_drag, .tick = remote_tick,
    .tick_hz = TICK_HZ, .grid = true, .keep_awake = true,
    .diagonals = true,                  /* the pointer's */
};
