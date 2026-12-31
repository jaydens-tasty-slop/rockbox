/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Notes fall towards a keyboard and are heard as they reach it. Each channel
 * has its colour, the one it has in the strip below. */
#include "midi.h"
#include "../common/player.h"
#include "../common/strip.h"

#define LOWEST_DRUM     35
#define DRUM_PLACES     47
#define FEWEST_WHITES   21              /* three octaves */
#define KEYS_IN_OCTAVE  12
#define WHITES_IN_OCTAVE 7

/* The white key that a key is, or is just above */
static const uint8_t white_below[KEYS_IN_OCTAVE] = {
    0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6,
};
static const bool is_black[KEYS_IN_OCTAVE] = {
    false, true, false, true, false, false, true, false, true, false, true,
    false,
};

/* The part of the keyboard that is shown: whole octaves and what is left */
struct keyboard {
    struct rect area;                   /* across; the height is the view's */
    int first_white, whites;            /* counted from key 0 */
};

static int white_number(int key)
{
    return key / KEYS_IN_OCTAVE * WHITES_IN_OCTAVE +
           white_below[key % KEYS_IN_OCTAVE];
}

/* The song's range, in the middle of at least three octaves */
static struct keyboard keyboard_for_song(struct rect area)
{
    int low = white_number(midi_song.lowest_key);
    int high = white_number(midi_song.highest_key);
    int whites = MAX(high - low + 1, FEWEST_WHITES);

    if (low > high) {                   /* drums only */
        low = white_number(60);
        high = low;
    }
    low = MAX((low + high + 1 - whites) / 2, 0);
    return (struct keyboard){ area, low, whites };
}

static int white_x(const struct keyboard *keyboard, int number)
{
    return keyboard->area.x + (number - keyboard->first_white) *
           keyboard->area.w / keyboard->whites;
}

/* Across: where a key is. A black one is on the edge of two white ones. */
static struct rect key_place(const struct keyboard *keyboard, int key)
{
    int number = white_number(key);
    struct rect place = keyboard->area;
    int left = white_x(keyboard, number);
    int right = white_x(keyboard, number + 1);

    if (is_black[key % KEYS_IN_OCTAVE]) {
        int width = MAX((right - left) * 2 / 3, 2);

        place.x = right - width / 2;
        place.w = width;
    } else {
        place.x = left;
        place.w = MAX(right - left - (right - left > 3), 1);
    }
    return place;
}

/* ---- notes ---- */

/* The first note that may still be seen: they are in the order they start,
 * and one that began long ago may last until now */
static int first_note_from(long time)
{
    int low = midi_file_first_note(), high = midi_file_notes_read();
    uint32_t start = MAX(time - UINT16_MAX, 0);

    while (low < high) {
        int middle = (low + high) / 2;

        if (midi_file_note(middle)->start < start)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}

static int y_at(struct rect view, long time, long now)
{
    return rect_bottom(view) - (time - now) * view.h / PICTURE_TIME;
}

/* A drum has no pitch here: a line across for the ones that beat time */
static void draw_beat(struct rect view, const struct note *note, long now)
{
    ui_color color = channel_color(MAX(midi_strip_channel(DRUM_CHANNEL), 0));
    bool is_kick = note->key == 35 || note->key == 36;
    bool is_snare = note->key == 38 || note->key == 40 || note->key == 39;
    int y = y_at(view, note->start, now);

    if (is_kick || is_snare)
        ui_fill_alpha((struct rect){ view.x, y - 1, view.w, 1 },
                      color, is_kick ? 150 : 70);
    /* with nothing but drums, each has a place across */
    if (midi_song.highest_key == 0) {
        int across = ui_clamp(note->key - LOWEST_DRUM, 0, DRUM_PLACES - 1);

        ui_fill(rect_offset(rect_column((struct rect){ view.x, 0, view.w, 5 },
                                        across, DRUM_PLACES, 1), 0, y - 5),
                color);
    }
}

static void draw_note(const struct keyboard *keyboard, struct rect view,
                      const struct note *note, long now)
{
    int channel = midi_strip_channel(note->channel);
    struct rect bar = key_place(keyboard, note->key);
    int bottom = MIN(y_at(view, note->start, now), rect_bottom(view));
    int top = MAX(y_at(view, note->start + note->length, now), view.y);
    ui_color color = channel_color(MAX(channel, 0));

    if (channel < 0 || player_is_muted(channel) || bottom <= view.y)
        return;
    bar.y = MIN(top + 1, bottom - 2);
    bar.h = bottom - bar.y;
    if (is_black[note->key % KEYS_IN_OCTAVE])
        color = ui_mix(color, 0x000000, 22);
    if (bar.w >= 5 && bar.h >= 5)
        ui_fill_round(bar, 2, color);
    else
        ui_fill(bar, color);
}

/* The channel that sounds each key, + 1 */
static uint8_t sounding[MIDI_KEYS];

static void draw_notes(const struct keyboard *keyboard, struct rect view,
                       long now)
{
    memset(sounding, 0, sizeof(sounding));
    for (int i = first_note_from(now); i < midi_file_notes_read(); i++) {
        const struct note *note = midi_file_note(i);
        long start = note->start, end = start + note->length;

        if (start > now + PICTURE_TIME)
            break;
        if (note->channel == DRUM_CHANNEL) {
            if (start >= now)
                draw_beat(view, note, now);
            continue;
        }
        if (end < now)
            continue;
        draw_note(keyboard, view, note, now);
        if (start <= now)
            sounding[note->key] = note->channel + 1;
    }
}

/* ---- the keyboard ---- */

static void draw_key(const struct keyboard *keyboard, struct rect keys,
                     int key)
{
    bool black = is_black[key % KEYS_IN_OCTAVE];
    struct rect place = key_place(keyboard, key);
    int channel = sounding[key] ? midi_strip_channel(sounding[key] - 1) : -1;
    ui_color color = black ? 0x202226 : 0xe8e6e1;

    if (channel >= 0 && !player_is_muted(channel))
        color = channel_color(channel);
    place.y = keys.y;
    place.h = black ? keys.h * 3 / 5 : keys.h;
    ui_fill(place, color);
}

static void draw_keyboard(const struct keyboard *keyboard, struct rect keys)
{
    static const bool colors[] = { false, true };       /* black on top */

    ui_fill(keys, 0x6a6a6a);
    for (int i = 0; i < 2; i++)
        for (int key = 0; key < MIDI_KEYS; key++) {
            int number = white_number(key) - keyboard->first_white;

            if (is_black[key % KEYS_IN_OCTAVE] == colors[i] && number >= 0 &&
                number < keyboard->whites)
                draw_key(keyboard, keys, key);
        }
}

/* A faint line at each C, to follow a note down */
static void draw_octaves(const struct keyboard *keyboard, struct rect view)
{
    for (int number = 0; number < 11 * WHITES_IN_OCTAVE;
         number += WHITES_IN_OCTAVE) {
        int x = white_x(keyboard, number);

        if (number > keyboard->first_white && x < rect_right(view))
            ui_fill((struct rect){ x - 1, view.y, 1, view.h },
                    ui_mix(ui_colors.background, ui_colors.outline, 50));
    }
}

void falling_draw(struct rect area, const struct channel_strip *strip,
                  const struct moment *moment)
{
    struct keyboard keyboard = keyboard_for_song(area);
    struct rect keys = rect_cut_bottom(&area, MAX(area.h / 7, 12));
    struct rect previous;

    (void)strip;
    draw_octaves(&keyboard, area);
    previous = ui_clip(area);
    draw_notes(&keyboard, area, moment->time);
    ui_clip_restore(previous);
    draw_keyboard(&keyboard, keys);
}
