/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the camera sees, until there is a QR code with an account in it. The
 * camera writes its picture into the framebuffer, where it's read. */
#include "scan.h"
#include "../qr_read.h"
#include "../../camera/arena.h"
#include "../../camera/device.h"
#include "lib/helper.h"
#include "lib/ui/ui.h"

#define TICK_HZ 25
#define MARK 24                         /* the length of the frame's corners */
#define GIVE_UP_AFTER (120 * HZ)
#define LONGEST_SEARCH (HZ * 3 / 2)     /* in one picture */
#define SAY_FOR (2 * HZ)
#define HELP_AFTER (3 * HZ)             /* of a code that can't be read */

static enum scan_result result;         /* why it leaves */
static bool is_open;
static bool is_shown;                   /* the preview is on */
static struct qr_work *work;
static uint8_t *grey;
static uint8_t *memory;                 /* all of it, to be cleared */
static size_t memory_size;
static struct scan_request *request;    /* in the arena: only once that is
                                         * back */

static int next_look;
static long give_up_at, search_until;

/* Copies, for the app's memory is lent. The second ones are spoken. */
static char texts[2][SCAN_TEXTS][64];
static enum scan_text words = SCAN_HINT;
static long words_until;                /* then the hint again */
static long unread_since, unread_until; /* a code is there */

static void copy_texts(void)
{
    for (int i = 0; i < SCAN_TEXTS; i++) {
        rb->strlcpy(texts[0][i], request->texts[i], sizeof(texts[0][i]));
        rb->strlcpy(texts[1][i], request->spoken[i], sizeof(texts[1][i]));
    }
    ui_mirror_resume(request->is_mirrored);
}

/* In draw() */
static const char *text_of(enum scan_text text)
{
    return texts[ui_is_read()][text];
}

/* ---- the camera and the memory ---- */

static void *take(size_t size)
{
    size_t left = memory_size;
    uint8_t *taken = memory;

    ALIGN_BUFFER(taken, left, 32);
    if (left < size)
        return NULL;
    memory_size = left - size;
    memory = taken + size;
    return taken;
}

static enum scan_result open_camera(size_t pixels)
{
    const struct camera_mode *modes;
    void *copy, *for_camera;

    if (!camera_modes(CAMERA_STILLS, &modes))
        return SCAN_NO_CAMERA;
    copy = take(arena_used(request->memory_end));
    work = take(sizeof(*work));
    grey = take(pixels);
    for_camera = take(camera_memory());
    if (!copy || !work || !grey || !for_camera)
        return SCAN_NO_MEMORY;
    ui_log("scan: %d bytes left", (int)memory_size);

    arena_save(request->memory_end, copy);
    switch (camera_open(CAMERA_STILLS, modes, for_camera)) {
    case CAMERA_OK:
        is_open = true;
        return SCAN_GIVEN_UP;
    case CAMERA_MISSING:
        return SCAN_NO_CAMERA;
    default:
        return SCAN_FAILED;
    }
}

/* ---- the screen ---- */

struct layout { struct rect header, picture, words; };

static struct layout lay_out(void)
{
    struct rect area = ui_screen_area();
    struct layout layout;
    int under = LCD_HEIGHT - rect_bottom(area);

    /* every pixel of the picture counts: the short words may lie between
     * round corners */
    layout.header = rect_cut_top(&area, ui_metrics.header);
    rect_cut_bottom(&area, MAX(ui_metrics.text - under, 0));
    layout.words = (struct rect){ 0, rect_bottom(area), LCD_WIDTH,
                                  ui_metrics.text };
    /* the camera writes whole rows */
    layout.picture = (struct rect){ 0, area.y, LCD_WIDTH,
                                    MIN(area.h, LCD_WIDTH) };
    return layout;
}

static void draw(void)
{
    struct layout at = lay_out();
    struct rect area = ui_screen_area();

    ui_header(&area, text_of(SCAN_TITLE), false);
    ui_fill(at.picture, 0);             /* until the camera's first */
    ui_text(at.words, text_of(words), ui_colors.text, UI_CENTER);
}

static struct rect lent_rows(void)
{
    return is_shown ? lay_out().picture : (struct rect){ 0, 0, 0, 0 };
}

/* The frame: the corners of the largest square, on the camera's picture */
static void draw_marks(struct rect picture)
{
    struct rect frame = rect_centered(picture, picture.h - 8, picture.h - 8);
    int right = rect_right(frame), bottom = rect_bottom(frame);

    rb->lcd_set_foreground(ui_native_color(ui_colors.accent));
    for (int i = 0; i < 4; i++) {
        bool is_right = i % 2, is_low = i / 2;

        rb->lcd_fillrect(is_right ? right - MARK : frame.x,
                         is_low ? bottom - 3 : frame.y, MARK, 3);
        rb->lcd_fillrect(is_right ? right - 3 : frame.x,
                         is_low ? bottom - MARK : frame.y, 3, MARK);
    }
}

static void read_grey(struct rect picture)
{
    const struct viewport *vp = rb->lcd_set_viewport(NULL);
    const fb_data *row = vp->buffer->fb_ptr + picture.y * vp->buffer->stride;
    uint8_t *to = grey;

    for (int y = 0; y < picture.h; y++, row += vp->buffer->stride)
        for (int x = 0; x < picture.w; x++)
            *to++ = FB_UNPACK_GREEN(row[x]);
}

static void say(enum scan_text new_words)
{
    words_until = *rb->current_tick + SAY_FOR;
    if (words != new_words)
        ui_redraw_rect(lay_out().words);
    words = new_words;
}

/* A code has been there for a while. Without its cells: what a finger can
 * do about it. */
static void help(void)
{
    int side = lay_out().picture.h;

    if (!work->side)
        return;                         /* the other looks don't see it */
    if (TIME_AFTER(*rb->current_tick, unread_until + HZ))
        unread_since = *rb->current_tick;
    unread_until = *rb->current_tick;
    if (TIME_AFTER(*rb->current_tick, unread_since + HELP_AFTER))
        say(work->side < side * 3 / 5 ? SCAN_CLOSER : SCAN_STILL);
}

/* ---- the search ---- */

static void leave_with(enum scan_result new_result)
{
    result = new_result;
    ui_quit();
}

static bool is_meant(const char *text)
{
    return !rb->strncasecmp(text, "otpauth", 7);
}

static bool leads_away(const struct ui_event *event)
{
    return event->type == UI_KEY_BACK ||
           (event->type == UI_ACTIVATE && event->target == UI_ID_BACK);
}

static bool go_on(void)
{
    return TIME_BEFORE(*rb->current_tick, search_until) &&
           !ui_wants_away(leads_away);
}

/* Each picture gets another look: a light code on a dark screen is found a
 * little later, and the pictures come often enough */
static void search(struct rect picture)
{
    bool is_any_code;

    search_until = *rb->current_tick + LONGEST_SEARCH;
    if (qr_read(work, grey, picture.w, picture.h, &qr_looks[next_look],
                is_meant, go_on, &is_any_code)) {
        leave_with(SCAN_FOUND);
        return;
    }
    next_look = (next_look + 1) % QR_LOOKS;
    if (is_any_code)
        say(SCAN_OTHER_CODE);
    else
        help();
}

static void tick(void)
{
    struct rect picture = lay_out().picture;
    bool has_picture;

    rb->reset_poweroff_timer();
    if (!is_shown) {                    /* the screen is drawn by now */
        camera_preview(picture);
        is_shown = true;
    }
    if (camera_step(&has_picture) != CAMERA_OK)
        leave_with(SCAN_FAILED);
    else if (TIME_AFTER(*rb->current_tick, give_up_at))
        leave_with(SCAN_NOT_FOUND);
    else if (has_picture) {
        read_grey(picture);
        draw_marks(picture);
        rb->lcd_update_rect(picture.x, picture.y, picture.w, picture.h);
        search(picture);
    }
    if (words != SCAN_HINT && TIME_AFTER(*rb->current_tick, words_until))
        say(SCAN_HINT);
}

/* Also before USB gets the card and before the player switches off. The
 * order matters: arena.h. */
static void leave(enum plugin_status status)
{
    (void)status;
    if (is_open)
        ui_boost_cpu(false);
    is_open = false;
    camera_close();
    arena_restore();
    ui_log("scan: closed, the memory is back, status %d", (int)status);
    request->result = result;
    if (result == SCAN_FOUND)
        rb->strlcpy(request->text, (char *)work->data.payload,
                    sizeof(request->text));
    memory = arena_work_memory(&memory_size);
    rb->memset(memory, 0, memory_size); /* it had the secret, and more */
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_screen scan_screen = {
        .name = "scan", .draw = draw, .tick = tick, .tick_hz = TICK_HZ,
        .keep_awake = true, .lent_rows = lent_rows,
    };
    static const struct ui_app scanner = {
        .name = "scanner", .first = &scan_screen, .leave = leave,
        .uses_plugin_buffer = true, .without_now_playing = true,
        .leaves_before_usb = true,
    };
    struct layout at;

    request = (struct scan_request *)parameter;
    copy_texts();
    memory = arena_work_memory(&memory_size);
    ui_theme_load();                    /* the layout needs it */
    at = lay_out();
    result = open_camera(at.picture.w * at.picture.h);
    if (!is_open) {
        leave(PLUGIN_OK);
        return PLUGIN_OK;
    }
    ui_boost_cpu(true);
    give_up_at = *rb->current_tick + GIVE_UP_AFTER;
    return ui_run(&scanner);
}
