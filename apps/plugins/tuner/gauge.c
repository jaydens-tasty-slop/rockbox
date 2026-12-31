/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An arc from 50 cents too low to 50 too high. A light on it is the pitch. At
 * the long mark in the middle it is right, and the whole arc lights up. */
#include "tuner.h"
#include "fixedpoint.h"
#include "plugintexts/tuner.h"

#define RANGE           500     /* tenths of a cent to each side */
#define SWEEP_DEGREES   62      /* and how far round that is */
#define MARK_EVERY      100
#define FOLLOW_TICKS    (HZ / 5)

static struct ui_anim light;            /* tenths of a cent */

void gauge_follow(void)
{
    int off = ui_clamp(reading.off, -RANGE, RANGE);

    ui_anim_retarget(&light, off, FOLLOW_TICKS);
}

/* ---- places on the arc ---- */

struct arc { int center_x, center_y, radius, thickness; };
struct place { int x, y; };             /* 1/16 pixels */

static struct place place_on(const struct arc *arc, int off, int radius)
{
    int64_t turn = ((int64_t)1 << 32) * SWEEP_DEGREES / 360 / RANGE * off;
    long cosine, sine = fp_sincos((uint32_t)turn, &cosine);

    radius = UI_SUBPIXELS(radius);
    return (struct place){
        UI_SUBPIXELS(arc->center_x) + (int)(((int64_t)radius * sine) >> 31),
        UI_SUBPIXELS(arc->center_y) - (int)(((int64_t)radius * cosine) >> 31),
    };
}

static struct arc lay_out(struct rect r)
{
    int above = UI_SMALL ? 3 : 6;       /* the light is wider than the arc */

    return (struct arc){
        .center_x = rect_mid_x(r),
        .center_y = r.y + above + r.w / 2,
        .radius = r.w / 2,
        .thickness = UI_SMALL ? 3 : 6,
    };
}

/* ---- drawing ---- */

static void draw_marks(const struct arc *arc)
{
    int outside = arc->radius - arc->thickness - (UI_SMALL ? 3 : 6);

    for (int off = -RANGE; off <= RANGE; off += MARK_EVERY) {
        bool middle = off == 0;
        int length = middle ? (UI_SMALL ? 5 : 10) : (UI_SMALL ? 2 : 4);
        struct place from = place_on(arc, off, outside);
        struct place to = place_on(arc, off, outside - length);
        ui_line_sub(from.x, from.y, to.x, to.y,
                    UI_SUBPIXELS(UI_SMALL ? 1 : 2),
                    middle ? ui_colors.text : ui_colors.text_dim, 255);
    }
}

static ui_color light_color(void)
{
    if (!reading.sounding)
        return ui_colors.text_dim;
    return reading.in_tune ? ui_colors.positive : ui_colors.accent;
}

static void draw_light(const struct arc *arc)
{
    struct place place = place_on(arc, ui_anim_value(&light),
                                  arc->radius - arc->thickness / 2);
    int radius = UI_SUBPIXELS(UI_SMALL ? 4 : 9);

    /* a gap around it keeps it apart from an arc of its colour */
    ui_circle_sub(place.x, place.y, radius + UI_SUBPIXELS(UI_SMALL ? 1 : 3),
                  ui_colors.background, 255);
    ui_circle_sub(place.x, place.y, radius, light_color(), 255);
}

static void draw_arc(const struct arc *arc)
{
    bool right = reading.in_tune && reading.sounding &&
                 !tuner_tone_playing();

    ui_arc(arc->center_x, arc->center_y, arc->radius, arc->thickness,
           360 - SWEEP_DEGREES, 360 + SWEEP_DEGREES,
           right ? ui_colors.positive : ui_colors.outline);
}

static void draw_note(struct rect r)
{
    bool playing = tuner_tone_playing();
    int note = playing ? tuner_tone_note() : reading.note;
    ui_color color = ui_colors.text;

    if (!playing && !reading.sounding)
        color = ui_colors.text_dim;
    else if (!playing && reading.in_tune)
        color = ui_colors.positive;
    draw_note_name(r, note_name(tuner_written(note), saved.flats), color);
}

void gauge_draw(struct rect r)
{
    struct arc arc = lay_out(r);
    bool heard = reading.note != NO_NOTE && !tuner_tone_playing();

    if (!ui_visible(r))
        return;
    draw_arc(&arc);
    draw_marks(&arc);
    if (heard)
        draw_light(&arc);
    if (ui_anim_running(&light))
        ui_animate(r);

    rect_cut_top(&r, UI_SMALL ? 20 : 38);
    if (heard || tuner_tone_playing())
        draw_note(r);
    else
        ui_text(r, ui_tr(TUNER_PLAY_A_NOTE), ui_colors.text_dim, UI_CENTER);
}
