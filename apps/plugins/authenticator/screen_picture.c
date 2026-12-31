/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The QR code in a photo or a screenshot on the card. */
#include "authenticator.h"
#include "picture_grey.h"
#include "qr_read.h"

enum { ID_OTHER = 1 };

/* Of the grey picture. The more, the smaller a code may be in it, but it's
 * there twice, for each look at it spoils one, and JPEGs need this much
 * themselves */
#define MOST_PIXELS (QR_BLOCK * QR_BLOCK * (QR_MOST_BLOCKS - 400))
#define TICK_HZ 20
#define DECODER_MEMORY (80 * 1024)

#ifdef SIMULATOR
/* As much as the smallest player has: a simulator gives megabytes */
#define MOST_MEMORY (480 * 1024)
#else
#define MOST_MEMORY SIZE_MAX
#endif

static char path[MAX_PATH];
static bool is_looking, gave_up;
static ui_text_id problem;              /* once it isn't looking any more */

/* ---- the search ---- */

static bool leads_away(const struct ui_event *event)
{
    return event->type == UI_KEY_BACK || event->type == ui_backward_key() ||
           (event->type == UI_ACTIVATE && event->target == UI_ID_BACK);
}

static bool go_on(void)
{
    gave_up = gave_up || ui_wants_away(leads_away);
    return !gave_up;
}

static ui_text_id no_code_in(const struct picture *picture)
{
    return picture->kind == PICTURE_COARSE_JPEG
         ? AUTHENTICATOR_NO_QR_COARSE : AUTHENTICATOR_NO_QR;
}

/* 0: an account was found, and found_read() has it */
static ui_text_id search(const struct picture *picture, struct qr_work *work,
                         const uint8_t *grey, uint8_t *copy)
{
    const char *text = NULL;
    bool is_any_code = false;

    for (int i = 0; i < QR_LOOKS && !text; i++) {
        bool any;

        rb->memcpy(copy, grey, picture->width * picture->height);
        text = qr_read(work, copy, picture->width, picture->height,
                       &qr_looks[i], found_is_meant, go_on, &any);
        is_any_code = is_any_code || any;
    }
    ui_log("picture %dx%d: %s", picture->width, picture->height,
           text ? "an account" : is_any_code ? "another code" : "no code");
    if (text)
        return found_read((char *)work->data.payload);
    return is_any_code ? AUTHENTICATOR_QR_NO_ACCOUNT : no_code_in(picture);
}

static ui_text_id look(void)
{
    size_t size;
    uint8_t *memory, *start;
    struct picture picture;
    struct qr_work *work;
    int most;
    ui_text_id result;

    picture_look_at(path, &picture);
    ui_log("picture of kind %d, %dx%d", picture.kind, picture.width,
           picture.height);
    if (picture.kind == PICTURE_UNREADABLE)
        return AUTHENTICATOR_PICTURE_UNREADABLE;
    if (picture.kind == PICTURE_PNG)
        return AUTHENTICATOR_PICTURE_PNG;
    if (picture.kind == PICTURE_UNKNOWN)
        return AUTHENTICATOR_NO_PICTURE;

    memory = start = rb->plugin_get_audio_buffer(&size);
    size = MIN(size, MOST_MEMORY);
    ALIGN_BUFFER(memory, size, 32);
    if (size < sizeof(struct qr_work) + 2 * DECODER_MEMORY)
        return AUTHENTICATOR_PICTURE_MEMORY;
    work = (struct qr_work *)memory;
    memory += sizeof(struct qr_work);
    most = (size - sizeof(struct qr_work)) / 2 & ~31;
    result = picture_read_grey(path, &picture, memory,
                               MIN(most, MOST_PIXELS), QR_MOST_SIDE,
                               memory + most, most, go_on)
           ? search(&picture, work, memory, memory + most)
           : AUTHENTICATOR_PICTURE_SAVE_PLAIN;
    /* the picture and the text have the secret */
    rb->memset(start, 0, size);
    rb->plugin_release_audio_buffer();
    return result;
}

/* Once the screen says what is going on */
static void tick(void)
{
    if (!is_looking)
        return;
    ui_boost_cpu(true);
    problem = look();
    ui_boost_cpu(false);
    is_looking = false;
    ui_set_tick_rate(0);
    if (!problem)
        found_open(path);
    else if (!gave_up)
        ui_say(ui_tr(problem));
    ui_redraw();
}

/* ---- the screen ---- */

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(AUTHENTICATOR_FROM_PICTURE), false);
    if (!is_looking)
        ui_button(ui_cut_button_row(&area), ui_tr(AUTHENTICATOR_OTHER_PICTURE),
                  UI_PRIMARY, ID_OTHER);
    rect_cut_top(&area, ui_metrics.gap);
    ui_text_wrapped(area, ui_tr(is_looking ? AUTHENTICATOR_LOOKING : problem),
                    ui_colors.text, UI_LEFT);
}

static void start(void)
{
    is_looking = true;
    gave_up = false;
    ui_set_tick_rate(TICK_HZ);
}

static bool event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE || event->target != ID_OTHER)
        return false;
    if (choose_file(path))
        start();
    return true;
}

void picture_open(const char *new_path)
{
    static const struct ui_screen picture_screen = {
        .name = "picture", .draw = draw, .event = event, .tick = tick,
        .tick_hz = TICK_HZ,
    };

    if ((rb->audio_status() & AUDIO_STATUS_PLAY) &&
            !ui_confirm(ui_tr(AUTHENTICATOR_LOOKING_STOPS_MUSIC)))
        return;
    rb->strlcpy(path, new_path, sizeof(path));
    ui_push(&picture_screen);
    start();
    ui_set_focus(ID_OTHER);
}
