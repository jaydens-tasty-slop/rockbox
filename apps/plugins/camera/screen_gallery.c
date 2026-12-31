/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What has been taken, one at a time, the newest first. */
#include "camera.h"
#include "avi_repair.h"
#include "gallery_pictures.h"

#define TICK_HZ       20
#define SLIDE_TICKS   (HZ / 4)

enum { ID_OPEN = 1, ID_DELETE };

static struct {
    int shown;
    int drag;                           /* pixels from its place */
    struct ui_anim slide;               /* the same, back to 0 */
    bool has_memory;
    int seconds;                        /* of a video; -1: not known */
} view;

/* ---- layout ---- */

struct layout { struct rect picture, caption, buttons; };

static struct layout lay_out(void)
{
    struct rect area = ui_screen_area();
    struct layout layout;

    rect_cut_top(&area, ui_metrics.header);
#if !UI_TOUCH
    ui_cut_key_hint(&area);
#else
    layout.buttons = ui_cut_buttons(&area);
    rect_cut_bottom(&area, ui_metrics.gap);
#endif
    layout.caption = rect_cut_bottom(&area, ui_metrics.text + 2);
    rect_cut_bottom(&area, ui_metrics.gap / 2);
    layout.picture = area;
    return layout;
}

static struct rect picture_strip(void)
{
    struct rect strip = lay_out().picture;

    return (struct rect){ 0, strip.y, LCD_WIDTH, strip.h };
}

/* ---- drawing ---- */

/* A dark disc with a triangle: this one plays */
static void draw_play_sign(struct rect picture)
{
    int radius = UI_SMALL ? 12 : 24;
    int x = rect_mid_x(picture), y = rect_mid_y(picture);

    ui_circle_alpha(x, y, radius, 0x000000, 150);
    ui_icon(rect_centered(picture, radius, radius), UI_ICON_PLAY, 0xffffff);
}

static void draw_picture(struct rect area, int index)
{
    struct loaded_picture picture;
    enum picture_state state = gallery_picture(index, &picture);

    if (state == PICTURE_IS_BAD) {
        ui_message(area, UI_ICON_FILE, "Can't be shown", NULL);
        return;
    }
    if (state == PICTURE_WAITS) {
        ui_text(area, "...", ui_colors.text_dim, UI_CENTER);
        return;
    }
    area = rect_centered(area, picture.width, picture.height);
    ui_image(area, picture.pixels, picture.width);
    if (gallery_shot(index)->is_video)
        draw_play_sign(area);
}

static int offset(void)
{
    return view.drag + ui_anim_value(&view.slide);
}

static void draw_pictures(struct rect area)
{
    struct rect strip = picture_strip(), before = ui_clip(strip);

    for (int i = -1; i <= 1; i++) {
        int index = view.shown + i;
        struct rect place = rect_offset(area, i * LCD_WIDTH + offset(), 0);

        if (index >= 0 && index < gallery_count() &&
            place.x < LCD_WIDTH && rect_right(place) > 0)
            draw_picture(place, index);
    }
    ui_clip_restore(before);
    if (ui_anim_running(&view.slide))
        ui_animate(strip);
}

/* "2026-12-22 23:15", the time by the player's setting, and how long a video is */
static void draw_caption(struct rect area)
{
    const struct shot *shot = gallery_shot(view.shown);
    char text[48], part[12];
    int used = 0;
    int year = shot->date ? 5 : 0;      /* "2026-": what can be left out */

    if (shot->date) {
        ui_format_clock(part, sizeof(part), shot->time / 10000,
                        shot->time / 100 % 100);
        used = rb->snprintf(text, sizeof(text), "%u-%02u-%02u %s",
                            (unsigned)shot->date / 10000,
                            (unsigned)shot->date / 100 % 100,
                            (unsigned)shot->date % 100, part);
    } else
        used = rb->snprintf(text, sizeof(text), "Number %u",
                            (unsigned)shot->number);
    if (view.seconds >= 0)
        rb->snprintf(text + used, sizeof(text) - used, "   %s",
                     ui_format_seconds(part, sizeof(part), view.seconds));
    ui_text(area, ui_line_that_fits(area.w, text, text + year),
            ui_colors.text_dim, UI_CENTER);
}

static void draw_buttons(struct rect r)
{
#if UI_TOUCH
    bool is_video = gallery_shot(view.shown)->is_video;

    ui_buttons_in(r, (struct ui_choice){ "Delete", UI_NEGATIVE, ID_DELETE },
                  (struct ui_choice){ is_video ? "Play" : "Zoom", UI_PRIMARY,
                                      ID_OPEN });
#else
    (void)r;
#endif
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = lay_out();
    char title[32] = "Taken";

    if (gallery_count())
        rb->snprintf(title, sizeof(title), "%d of %d", view.shown + 1,
                     gallery_count());
    ui_header(&area, title, false);
    if (!gallery_count()) {
        ui_key_hint(&area, NULL, NULL);
        ui_message(area, UI_ICON_NONE,
                   view.has_memory ? "No pictures yet" : "Too little memory",
                   view.has_memory ? "What you take with the camera is here."
                                   : "Pictures are in DCIM on the card.");
        return;
    }
    ui_key_hint(&area, gallery_shot(view.shown)->is_video ? "Play" : "Zoom",
                view.shown + 1 < gallery_count() ? "Older" : NULL);
    draw_pictures(layout.picture);
    draw_caption(layout.caption);
    draw_buttons(layout.buttons);
}

/* ---- actions ---- */

static void read_length(void)
{
    const struct shot *shot = gallery_shot(view.shown);
    struct avi_format format;
    char path[MAX_PATH];
    uint32_t pictures;

    view.seconds = -1;
    if (!gallery_count() || !shot->is_video)
        return;
    roll_path(shot, path);
    if (avi_read_info(path, &format, &pictures))
        view.seconds = pictures / format.frames_per_second;
}

/* 1: older, -1: newer. false: there is none. */
static bool show_other(int direction)
{
    int index = view.shown + direction;

    if (index < 0 || index >= gallery_count())
        return false;
    view.shown = index;
    ui_anim_start(&view.slide, offset() + direction * LCD_WIDTH, 0,
                  SLIDE_TICKS, UI_EASE_OUT);
    view.drag = 0;
    read_length();
    ui_redraw();
    return true;
}

static void slide_back(void)
{
    ui_anim_start(&view.slide, offset(), 0, SLIDE_TICKS, UI_EASE_OUT);
    view.drag = 0;
    ui_redraw_rect(picture_strip());
}

static void delete_shown(void)
{
    if (!ui_confirm(gallery_shot(view.shown)->is_video
                    ? "Delete this video?" : "Delete this photo?"))
        return;
    if (!gallery_delete(view.shown)) {
        ui_toast("Not deleted");
        return;
    }
    view.shown = ui_clamp(view.shown, 0, gallery_count() - 1);
    read_length();
}

/* In the player's app for such files. This one ends then. */
static void open_shown(void)
{
    char path[MAX_PATH], plugin[MAX_PATH];

    roll_path(gallery_shot(view.shown), path);
    if (rb->filetype_get_plugin(rb->filetype_get_attr(path), plugin,
                                sizeof(plugin)))
        camera_leave_for(rb->plugin_open(plugin, path));
    else
        ui_toast("No app opens this file");
}

static void choose_action(void)
{
    static const char *const actions[] = { "Open", "Delete" };

    switch (ui_choose("Picture", actions, ARRAYLEN(actions), 0)) {
    case 0:
        open_shown();
        break;
    case 1:
        delete_shown();
        break;
    default:
        break;
    }
}

static bool touch_event(const struct ui_event *event)
{
    int swiped = ui_swipe(event);

    switch (event->type) {
    case UI_TOUCH_DRAG:
        if (!rect_contains(picture_strip(), event->start_x, event->start_y))
            return false;
        view.drag = event->x - event->start_x;
        ui_redraw_rect(picture_strip());
        return true;
    case UI_TOUCH_UP:
        if (!view.drag)
            return false;
        if (!swiped || !show_other(swiped))
            slide_back();
        return true;
    case UI_TOUCH_TAP:
        if (!rect_contains(picture_strip(), event->x, event->y))
            return false;
        open_shown();
        return true;
    default:
        return false;
    }
}

static bool event(const struct ui_event *event)
{
    if (!gallery_count())
        return false;
    switch (event->type) {
    case UI_ACTIVATE:
        if (event->target == ID_DELETE)
            delete_shown();
        else
            open_shown();
        return true;
    case UI_KEY_SELECT:
        if (UI_TOUCH)
            return false;               /* the button with the focus */
        open_shown();
        return true;
    case UI_KEY_MENU:
        choose_action();
        return true;
    case UI_KEY_RIGHT:
        if (!UI_TOUCH && event->repeat == 0)
            show_other(1);
        return !UI_TOUCH;
    case UI_KEY_LEFT:
        /* from the newest one on it goes back to the camera */
        return !UI_TOUCH && (event->repeat > 0 || show_other(-1));
    case UI_KEY_UP:
    case UI_KEY_DOWN:                   /* a controller, beside touch */
        return UI_TOUCH && event->repeat == 0 &&
               show_other(event->type == UI_KEY_DOWN ? 1 : -1);
    default:
        return touch_event(event);
    }
}

/* Reading waits until nothing moves, so that swiping stays smooth */
static void tick(void)
{
    int index;

    if (view.drag || ui_anim_running(&view.slide) || !gallery_count())
        return;
    if (gallery_load_next(view.shown, &index) && index == view.shown)
        ui_redraw_rect(picture_strip());
}

static void enter(void)
{
    struct rect picture = lay_out().picture;

    memset(&view, 0, sizeof(view));
    view.has_memory = gallery_open(picture.w, picture.h);
    read_length();
    ui_set_focus(ID_OPEN);
}

const struct ui_screen gallery_screen = {
    .name = "gallery", .enter = enter, .draw = draw, .event = event,
    .tick = tick, .tick_hz = TICK_HZ,
};
