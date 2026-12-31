/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What kind of file it is */
#include "app.h"
#include "recording.h"
#include "texts.h"

enum detail {
    DETAIL_LENGTH, DETAIL_RATE, DETAIL_BITS, DETAIL_CHANNELS, DETAIL_SIZE,
    DETAIL_LOUDEST, DETAIL_COUNT
};

static void describe(enum detail detail, char *text)
{
    const struct wave *wave = &recording.wave;

    switch (detail) {
    case DETAIL_LENGTH:
        text_time(text, wave_milliseconds(wave, wave->frames), 1);
        break;
    case DETAIL_RATE:
        rb->snprintf(text, TEXT_SIZE, "%lu Hz", (unsigned long)wave->rate);
        break;
    case DETAIL_BITS:
        rb->snprintf(text, TEXT_SIZE,
                     wave->is_float ? ui_tr(WAVEVIEW_FLOAT) : "%d",
                     wave->bits);
        break;
    case DETAIL_CHANNELS:
        rb->snprintf(text, TEXT_SIZE, "%d", wave->channels);
        break;
    case DETAIL_SIZE:
        rb->snprintf(text, TEXT_SIZE, "%lu KB",
                     (unsigned long)(recording.bytes / 1024));
        break;
    default:
        text_level(text, recording_loudest());
    }
}

static void draw_row(struct rect r, int index, bool focused)
{
    static const ui_text_id labels[DETAIL_COUNT] = {
        LANG_ID3_LENGTH, WAVEVIEW_RATE, WAVEVIEW_BITS, LANG_CHANNELS,
        WAVEVIEW_SIZE, WAVEVIEW_LOUDEST_SEEN,
    };
    char text[TEXT_SIZE];

    (void)focused;
    describe(index, text);
    ui_list_row(r, UI_ICON_NONE, ui_tr(labels[index]), text);
}

static struct ui_list list = { .count = DETAIL_COUNT, .draw_row = draw_row };

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(WAVEVIEW_FILE_DETAILS), false);
    ui_list(area, &list);
}

static bool event(const struct ui_event *event)
{
    return ui_list_event(&list, event);
}

const struct ui_screen details_screen = {
    .name = "details", .draw = draw, .event = event,
};
