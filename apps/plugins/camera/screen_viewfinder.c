/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the camera sees, and taking photos and videos. The driver draws the
 * picture, so everything else is beside it, and only what changed is drawn
 * again. */
#include "camera.h"
#include "controls.h"
#include "last_picture.h"
#include "layout.h"
#include "live.h"
#include "memory.h"
#include "photo.h"
#include "recorder.h"
#include "roll.h"
#include "saved.h"
#include "status_text.h"
#include "thumbnail.h"

#define TICK_HZ 50
/* So long without a tick, and something of the library's is over the screen,
 * such as the Now Playing sheet */
#define COVERED_TICKS (HZ / 10)

enum { ID_SHUTTER = 1, ID_GALLERY, ID_EXTRA, ID_AGAIN, ID_MODES };

static const uint8_t quality_percent[QUALITIES] = { 60, 80, 92 };

static struct {
    long photo_at;                      /* the self-timer; 0: not running */
    bool is_taking;
    struct shot video;                  /* the one that is recorded */
    int shown_seconds;
    long last_tick;
} view;

/* ---- layout ---- */

static struct layout layout(void)
{
    const struct camera_mode *mode = live_chosen_mode(saved.use);

    return mode ? lay_out(mode->width, mode->height) : lay_out(16, 9);
}

static struct rect whole_width(struct rect r)
{
    return (struct rect){ 0, r.y, LCD_WIDTH, r.h };
}

static void redraw_header(void)
{
    ui_redraw_rect(whole_width(layout().header));
}

/* From the mode buttons down */
static void redraw_controls(void)
{
    int top = layout().modes.y;

    ui_redraw_rect((struct rect){ 0, top, LCD_WIDTH, LCD_HEIGHT - top });
}

/* ---- drawing ---- */

static void draw_header(void)
{
    struct rect area = ui_screen_area();
    char text[STATUS_TEXT];

    /* spoken it is what opens, not how much room there is */
    if (live_state() == LIVE_MISSING || ui_is_read())
        rb->strcpy(text, "Camera");
    else
        status_text(text, saved.use, recorder_is_on());
    ui_header(&area, text, !recorder_is_on());
}

/* On the camera's picture, outside of draw() */
static void mark(int x, int y, int width, int height, uint32_t color)
{
    rb->lcd_set_foreground(ui_native_color(color));
    rb->lcd_fillrect(x, y, width, height);
}

/* Two on each side, at a third and two thirds */
static void mark_thirds(struct rect picture)
{
    enum { LENGTH = UI_SMALL ? 3 : 6 };

    for (int third = 1; third <= 2; third++) {
        int x = picture.x + picture.w * third / 3;
        int y = picture.y + picture.h * third / 3;

        mark(x, picture.y, 1, LENGTH, ui_colors.accent);
        mark(x, rect_bottom(picture) - LENGTH, 1, LENGTH, ui_colors.accent);
        mark(picture.x, y, LENGTH, 1, ui_colors.accent);
        mark(rect_right(picture) - LENGTH, y, LENGTH, 1, ui_colors.accent);
    }
}

static void mark_recording(struct rect picture)
{
    enum { WIDTH = UI_SMALL ? 1 : 3 };

    mark(picture.x, picture.y, picture.w, WIDTH, ui_colors.negative);
    mark(picture.x, rect_bottom(picture) - WIDTH, picture.w, WIDTH,
         ui_colors.negative);
    mark(picture.x, picture.y, WIDTH, picture.h, ui_colors.negative);
    mark(rect_right(picture) - WIDTH, picture.y, WIDTH, picture.h,
         ui_colors.negative);
}

static void draw_marks(void)
{
    if (recorder_is_on())
        mark_recording(live_shown());
    else
        mark_thirds(live_shown());
}

static bool has_marks(void)
{
    return recorder_is_on() || saved.thirds;
}

/* Why there is no picture; NULL: there is one, or it is about to come */
static const char *reason(const char **detail)
{
    switch (live_state()) {
    case LIVE_MISSING:
        *detail = "This player has none, or it doesn't answer.";
        return "No camera";
    case LIVE_FAILED:
        *detail = UI_TOUCH ? "Tap here to try again."
                           : "Select tries again.";
        return "The camera stopped";
    case LIVE_RESTING:
        *detail = UI_TOUCH ? "Tap here to switch it on."
                           : "Select switches it on.";
        return "The camera is off";
    default:
        return NULL;
    }
}

static void draw_picture(struct rect picture)
{
    const char *detail, *title = reason(&detail);

    if (!title) {
        ui_fill(picture, 0);
        if (view.is_taking)
            ui_text(picture, "Hold still", 0xffffff, UI_CENTER);
        return;
    }
    if (live_state() != LIVE_MISSING)
        ui_target(picture, ID_AGAIN);
    struct rect room = picture;
    rect_cut_top(&room, ui_metrics.text + 2 * ui_metrics.gap);
    ui_message(picture, UI_ICON_NONE, title,
               ui_words_that_fit(room, detail, "It doesn't answer."));
}

static void draw_recording_time(struct rect r)
{
    int seconds = recorder_seconds(), dot = r.h / 5;
    char time[16];

    ui_format_seconds(time, sizeof(time), seconds);
    int height = r.h * 7 / 10;
    int width = ui_digits_width(height, time);

    r = rect_centered(r, width + 4 * dot, height);
    if (seconds % 2 == 0)               /* it blinks */
        ui_circle(r.x + dot, rect_mid_y(r), dot, ui_colors.negative);
    rect_cut_left(&r, 4 * dot);
    ui_digits(r, time, ui_colors.text, UI_LEFT);
}

static void draw_extra(struct rect r)
{
    if (saved.use == CAMERA_STILLS)
        timer_button_draw(r, saved.timer_seconds, ID_EXTRA);
    else if (camera_sound_rate())
        sound_button_draw(r, saved.sound, ID_EXTRA);
}

static enum shutter_look shutter_look(void)
{
    if (recorder_is_on())
        return SHUTTER_RECORDS;
    if (live_state() != LIVE_ON)
        return SHUTTER_OFF;
    if (view.photo_at)
        return SHUTTER_COUNTS;
    return saved.use == CAMERA_STILLS ? SHUTTER_PHOTO : SHUTTER_VIDEO;
}

/* For speech, as the buttons are pictures. While sound is recorded nothing is
 * said: it would be in the video. */
static void say_buttons(void)
{
    const char *detail, *problem = reason(&detail);
    char text[32];

    if (problem)
        ui_name(ID_SHUTTER, problem);
    else if (!recorder_is_on())
        ui_name(ID_SHUTTER, saved.use == CAMERA_STILLS ? "Photo" : "Video");
    else if (!saved.sound)
        ui_name(ID_SHUTTER, "Stop");
    ui_name(ID_GALLERY, "Pictures");
    if (saved.use == CAMERA_VIDEO)
        rb->strlcpy(text, saved.sound ? "Sound, On" : "Sound, Off",
                    sizeof(text));
    else if (saved.timer_seconds)
        rb->snprintf(text, sizeof(text), "Self-timer, %d seconds",
                     saved.timer_seconds);
    else
        rb->strcpy(text, "Self-timer, Off");
    ui_name(ID_EXTRA, text);
}

static void draw(void)
{
    static const char *const modes[CAMERA_USES] = { "Photo", "Video" };
    struct layout at = layout();

    if (ui_is_read())
        say_buttons();
    draw_header();
    draw_picture(at.picture);
    shutter_draw(at.shutter, shutter_look(), view.photo_at - ui_now(),
                 MAX(saved.timer_seconds, 1) * HZ, ID_SHUTTER);
    if (recorder_is_on()) {
        draw_recording_time(at.modes);
        return;                         /* nothing else can be done */
    }
    ui_segments(at.modes, modes, CAMERA_USES, saved.use, ID_MODES);
    last_picture_draw(at.gallery, ID_GALLERY);
    draw_extra(at.extra);
}

/* ---- photos ---- */

static void say_and_look(const char *text)
{
    if (text)
        status_say(text);
    ui_say(text ? text : "OK");
    status_look_at_card();
}

static void add_thumbnail(struct photo_order *order)
{
    size_t size;
    void *memory = memory_after(camera_memory(), &size);

    if (!live_remove_marks())
        return;
    order->thumbnail = memory;
    order->thumbnail_size = thumbnail_make(live_shown(), memory, size);
}

static const char *take_photo(struct photo_order *order)
{
    struct shot shot;
    char path[MAX_PATH];
    uint32_t size;

    if (!roll_new_shot(&shot, false, path))
        return "Card not writable";
    order->path = path;
    order->taken = roll_time_now();
    switch (photo_take(order, &size)) {
    case PHOTO_TAKEN:
        break;
    case PHOTO_CARD_FULL:
        return "The card is full";
    case PHOTO_TOO_LARGE:
        return "Photo too large";
    default:
        live_set_failed();
        return "Not taken";
    }
    ui_log("photo %s %u", path, (unsigned)size);
    status_learn_photo(size);
    roll_add(&shot);
    last_picture_load(camera_memory());
    last_picture_pop();
    return NULL;
}

/* The picture goes dark while the camera is at work: that is the sign that
 * the photo is taken, and when to stop holding still */
static void photo_now(void)
{
    struct photo_order order = {
        .quality = quality_percent[saved.quality[CAMERA_STILLS]],
        .buffer = video_memory.buffer, .buffer_size = video_memory.size,
    };

    view.photo_at = 0;
    view.is_taking = true;
    add_thumbnail(&order);              /* while the preview is there */
    live_hide();
    ui_redraw_rect(layout().picture);
    ui_draw_now();
    say_and_look(take_photo(&order));
    view.is_taking = false;
    shutter_snap();
    ui_redraw();                        /* the camera may have used it */
}

/* ---- videos ---- */

static void start_video(void)
{
    char path[MAX_PATH];

    status_look_at_card();
    if (!roll_new_shot(&view.video, true, path) ||
        !recorder_start(path, live_chosen_mode(CAMERA_VIDEO),
                        quality_percent[saved.quality[CAMERA_VIDEO]],
                        saved.sound, status_free_kib(), &video_memory)) {
        status_say("The card is full");
        ui_say("The card is full");
    }
    view.shown_seconds = 0;
    ui_redraw();
}

/* `why`: NULL if the user stopped it */
static void stop_video(const char *why)
{
    enum avi_result result;

    status_learn_video(recorder_bytes(), recorder_seconds());
    result = recorder_stop();
    ui_log("video %u: %d, %d s", (unsigned)view.video.number, result,
           recorder_seconds());
    if (result == AVI_DONE || result == AVI_NOT_INDEXED) {
        roll_add(&view.video);
        last_picture_load(camera_memory());
        last_picture_pop();
    } else if (result == AVI_EMPTY)
        why = "Nothing recorded";
    else {
        roll_init();                    /* it is there, for a repair */
        why = "Card not writable";
    }
    say_and_look(why);
    ui_redraw();
}

static void check_video(void)
{
    if (live_state() != LIVE_ON)
        stop_video("Video kept");
    else
        switch (recorder_check()) {
        case RECORDER_CARD_FULL:
            stop_video("The card is full");
            break;
        case RECORDER_FILE_FULL:
            stop_video("As long as it can be");
            break;
        default:
            break;
        }
}

/* ---- actions ---- */

/* The camera as the settings have it. Never while it records. */
static void restart(void)
{
    view.photo_at = 0;
    live_start(saved.use);
    ui_redraw();
}

static void use_shutter(void)
{
    live_keep_on();
    if (recorder_is_on())
        stop_video(NULL);
    else if (live_state() != LIVE_ON)
        restart();
    else if (saved.use == CAMERA_VIDEO)
        start_video();
    else if (view.photo_at) {
        view.photo_at = 0;
        redraw_controls();
    } else if (saved.timer_seconds) {
        view.photo_at = *rb->current_tick + saved.timer_seconds * HZ;
        redraw_controls();
    } else
        photo_now();
}

static void set_use(enum camera_use use)
{
    if (use == saved.use)
        return;
    saved.use = use;
    restart();
}

static void use_extra(void)
{
    if (saved.use == CAMERA_VIDEO)
        saved.sound = !saved.sound;
    else
        saved.timer_seconds = saved.timer_seconds == 0 ? 3
                            : saved.timer_seconds == 3 ? 10 : 0;
    view.photo_at = 0;
    live_keep_on();
    redraw_controls();
}

static void open_screen(const struct ui_screen *screen)
{
    view.photo_at = 0;
    live_stop();
    ui_push(screen);
}

static bool activate(int target)
{
    switch (target) {
    case ID_SHUTTER:
        use_shutter();
        return true;
    case ID_AGAIN:
        restart();
        return true;
    case ID_GALLERY:
        open_screen(&gallery_screen);
        return true;
    case ID_EXTRA:
        use_extra();
        return true;
    case ID_MODES + CAMERA_STILLS:
    case ID_MODES + CAMERA_VIDEO:
        set_use(target - ID_MODES);
        return true;
    default:
        return false;
    }
}

/* While a video is recorded, going back only ends the video */
static bool recording_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_KEY_BACK:
    case UI_KEY_LEFT:
    case UI_KEY_SELECT:
        if (event->repeat == 0)
            stop_video(NULL);
        return true;
    case UI_ACTIVATE:
        return activate(event->target);
    default:
        return true;
    }
}

static bool event(const struct ui_event *event)
{
    if (recorder_is_on())
        return recording_event(event);
    switch (event->type) {
    case UI_ACTIVATE:
        return activate(event->target);
    case UI_KEY_SELECT:
        use_shutter();
        return true;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
        if (event->repeat == 0)
            set_use(saved.use == CAMERA_STILLS ? CAMERA_VIDEO
                                               : CAMERA_STILLS);
        return true;
    case UI_KEY_RIGHT:
        if (event->repeat == 0)
            open_screen(&gallery_screen);
        return true;
    case UI_KEY_LEFT:
        if (event->repeat == 0)
            ui_pop();
        return true;
    case UI_KEY_MENU:
        open_screen(&settings_screen);
        return true;
    default:
        return false;
    }
}

bool viewfinder_volume_key(int step)
{
    (void)step;
    if (ui_current() != &viewfinder_screen)
        return false;
    use_shutter();
    return true;
}

/* ---- time ---- */

/* The camera's own work, and what comes of it */
static void step(void)
{
    if (live_step())
        ui_redraw();
    if (recorder_is_on())
        check_video();
}

static void redraw_what_moves(void)
{
    if (status_has_changed())
        redraw_header();
    if (view.photo_at)
        ui_redraw_rect(layout().shutter);
    if (recorder_is_on() && recorder_seconds() != view.shown_seconds) {
        view.shown_seconds = recorder_seconds();
        ui_redraw_rect(whole_width(layout().modes));
        if (view.shown_seconds % 10 == 0)
            redraw_header();
    }
}

static void tick(void)
{
    view.last_tick = *rb->current_tick;
    live_show(layout().picture, has_marks() ? draw_marks : NULL);
    step();
    if (view.photo_at && live_state() != LIVE_ON)
        view.photo_at = 0;
    if (view.photo_at && !TIME_BEFORE(*rb->current_tick, view.photo_at))
        photo_now();
    redraw_what_moves();
}

void viewfinder_poll(void)
{
    if (live_state() != LIVE_ON ||
        TIME_BEFORE(*rb->current_tick, view.last_tick + COVERED_TICKS))
        return;
    /* the picture would be drawn over what covers the screen */
    live_hide();
    step();
}

void viewfinder_leave(void)
{
    if (recorder_is_on())
        stop_video(NULL);
    view.photo_at = 0;
    live_stop();
}

static void enter(void)
{
    static bool explained;

    last_picture_load(0);
    status_look_at_card();
    if (!UI_TOUCH && !explained)
        status_say("Left leaves");
    explained = true;
    view.last_tick = *rb->current_tick;
    restart();
    ui_set_focus(ID_SHUTTER);
}

const struct ui_screen viewfinder_screen = {
    .name = "viewfinder", .enter = enter, .draw = draw, .event = event,
    .tick = tick, .tick_hz = TICK_HZ, .lent_rows = live_shown,
};
