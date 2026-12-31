/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "status_text.h"
#include "live.h"
#include "recorder.h"
#include "saved.h"
#include "lib/ui/ui.h"

#define SAYING_TICKS (8 * HZ)

static uint32_t free_kib;
static const char *saying;
static long saying_until;
static uint32_t photo_bytes, video_bytes_per_second;    /* 0: not known */

void status_look_at_card(void)
{
    unsigned long total, left;

    rb->card_space(&total, &left);
    free_kib = left;
}

uint32_t status_free_kib(void)
{
    return free_kib;
}

void status_say(const char *text)
{
    saying = text;
    saying_until = *rb->current_tick + SAYING_TICKS;
}

bool status_has_changed(void)
{
    if (!saying || TIME_BEFORE(*rb->current_tick, saying_until))
        return false;
    saying = NULL;
    return true;
}

void status_learn_photo(uint32_t bytes)
{
    photo_bytes = bytes;
}

void status_learn_video(uint32_t bytes, int seconds)
{
    if (seconds >= 3)
        video_bytes_per_second = bytes / seconds;
}

/* ---- guesses ---- */

/* Bytes of a picture for each 16 pixels */
static uint32_t picture_bytes(enum camera_use use)
{
    static const uint8_t per_16_pixels[QUALITIES] = { 2, 3, 5 };
    const struct camera_mode *mode = live_chosen_mode(use);

    if (!mode)
        return 1;
    return mode->width * mode->height / 16 *
           per_16_pixels[saved.quality[use]];
}

static uint32_t photos_left(void)
{
    uint32_t bytes = photo_bytes ? photo_bytes : picture_bytes(CAMERA_STILLS);

    return free_kib / (bytes / 1024 + 1);
}

/* `used_kib`: of the card, since it was looked at */
static uint32_t seconds_left(uint32_t used_kib)
{
    const struct camera_mode *mode = live_chosen_mode(CAMERA_VIDEO);
    uint32_t bytes = video_bytes_per_second;

    if (!mode)
        return 0;
    if (!bytes)
        bytes = picture_bytes(CAMERA_VIDEO) * mode->frames_per_second +
                (saved.sound ? camera_sound_rate() * sizeof(int16_t) : 0);
    return (free_kib - MIN(used_kib, free_kib)) / (bytes / 1024 + 1);
}

/* ---- */

static void time_left_text(char text[STATUS_TEXT], uint32_t seconds)
{
    unsigned minutes = seconds / 60;

    if (minutes >= 600)                 /* nobody plans for the minutes */
        rb->snprintf(text, STATUS_TEXT, "%u h left", minutes / 60);
    else if (minutes >= 60)
        rb->snprintf(text, STATUS_TEXT, "%u h %u min left", minutes / 60,
                     minutes % 60);
    else
        rb->snprintf(text, STATUS_TEXT, "%u min left", minutes);
}

void status_text(char text[STATUS_TEXT], enum camera_use use,
                 bool is_recording)
{
    if (saying && !is_recording)
        rb->strlcpy(text, saying, STATUS_TEXT);
    else if (is_recording)
        time_left_text(text, seconds_left(recorder_bytes() / 1024));
    else if (use == CAMERA_VIDEO)
        time_left_text(text, seconds_left(0));
    else if (photos_left() > 9999)
        rb->strcpy(text, "9999+ left");
    else
        rb->snprintf(text, STATUS_TEXT, UI_SMALL ? "%u left"
                                                 : "%u photos left",
                     (unsigned)photos_left());
}
