/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * RockTrack on touch players: the sounds. Tap a value, drag its slider, hear
 * it on the piano; draw a wave with the finger.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "touch.h"

enum {
    ID_PREVIOUS = TOUCH_FIRST_ID, ID_NEXT, ID_NAME, ID_WAVE, ID_PIANO,
    ID_OCTAVE_DOWN, ID_OCTAVE_UP, ID_SLIDER, ID_SLIDER_STEPS,
    ID_SOURCE = ID_SLIDER_STEPS + 2, ID_FIELDS = 40,
};

enum { NAME_HEIGHT = 36, PICTURES_HEIGHT = 40, FIELD_HEIGHT = 30,
       FIELD_COLUMNS = 5, FIELD_ROWS = 3, OCTAVE_WIDTH = 34 };

static struct ui_slider slider = { .step = 1, .id = ID_SLIDER };

static bool is_drawn_wave(void)
{
    struct synth s;

    return sound_synth(instr_current(), &s) && s.src == SRC_WAVE;
}

/* ---- drawing ---- */

static void draw_name_row(struct rect r)
{
    const struct instr *in = instr_current();
    char name[32];

    ui_icon_button(rect_inset(rect_cut_left(&r, TOUCH_BUTTON_HEIGHT), 2, 2),
                   UI_ICON_BACK, UI_SECONDARY, ID_PREVIOUS);
    ui_icon_button(rect_inset(rect_cut_right(&r, TOUCH_BUTTON_HEIGHT), 2, 2),
                   UI_ICON_FORWARD, UI_SECONDARY, ID_NEXT);
    r = rect_inset(r, 2, 2);
    ui_target(r, ID_NAME);
    ui_fill_round(r, 6, ui_is_pressed(ID_NAME) ? ui_colors.outline
                                               : ui_colors.surface_high);
    r = rect_inset(r, 6, 0);
    fmt_hex2(name, app.cur_ins);
    touch_value(rect_cut_left(&r, 22), name, ins_colour(app.cur_ins));
    ui_icon(rect_cut_right(&r, 12), UI_ICON_DOWN, ui_colors.text_dim);
    ui_text(r, in ? in->name : ui_tr(ROCKTRACK_NO_SOUND), ui_colors.text,
            UI_LEFT);
}

static void draw_pictures(struct rect r)
{
    struct rect wave = rect_inset(rect_cut_left(&r, r.w * 3 / 5), 2, 1);

    r = rect_inset(r, 2, 1);
    if (is_drawn_wave())
        ui_target(wave, ID_WAVE);
    if (ui_visible(wave))
        wave_draw(wave.x, wave.y, wave.w, wave.h);
    if (ui_visible(r))
        envelope_draw(r.x, r.y, r.w, r.h);
    if (is_drawn_wave())
        ui_icon(rect_centered(rect_cut_right(&wave, 20), 14, 14),
                UI_ICON_EDIT, ui_colors.text);
}

static const ui_text_id source_names[SRC_COUNT] = {
    ROCKTRACK_SOURCE_SAMPLE, ROCKTRACK_SOURCE_PULSE, ROCKTRACK_SOURCE_TRIANGLE,
    ROCKTRACK_SOURCE_SAW, ROCKTRACK_SOURCE_SINE, ROCKTRACK_SOURCE_NOISE,
    ROCKTRACK_SOURCE_WAVE, ROCKTRACK_SOURCE_KICK, ROCKTRACK_SOURCE_SNARE,
    ROCKTRACK_SOURCE_HAT, ROCKTRACK_SOURCE_TOM,
};

static struct rect field_area(struct rect fields, int field)
{
    int index = field - I_SRC;

    return rect_cell(fields, index % FIELD_COLUMNS, FIELD_COLUMNS,
                     index / FIELD_COLUMNS, FIELD_ROWS, 1);
}

static void draw_field(struct rect r, int field)
{
    char label[8], value[24];
    bool is_chosen = app.ifield == field;
    int id = ID_FIELDS + field;

    ui_target(r, id);
    if (!ui_visible(r))
        return;
    sound_field_text(field, label, value, sizeof(value));
    if (field == I_SHAPE && is_drawn_wave())
        rb->strcpy(value, "EDIT");
    ui_fill_round(r, 5, is_chosen ? ui_colors.accent
                  : ui_is_pressed(id) ? ui_colors.surface_high
                                      : ui_colors.surface);
    ui_color ink = is_chosen ? ui_colors.on_accent : ui_colors.text;
    r = rect_inset(r, 0, 3);
    touch_label(rect_cut_top(&r, TOUCH_LABEL_HEIGHT), label,
                is_chosen ? ink : ui_colors.text_dim);
    if (text_width(value) < r.w)
        touch_value(r, value, ink);
    else
        touch_label(r, value, ink);
}

static void draw_control(struct rect r)
{
    struct synth s;

    ui_text(rect_cut_top(&r, ui_metrics.text),
            sound_field_help(app.ifield), ui_colors.text_dim, UI_CENTER);
    r = rect_inset(r, 2, 1);
    if (app.ifield == I_SRC) {
        sound_synth(instr_current(), &s);
        ui_button(r, ui_tr(source_names[s.src]), UI_SECONDARY, ID_SOURCE);
    } else if (sound_field_value(app.ifield, &slider.value, &slider.min,
                                 &slider.max)) {
        touch_slider(r, &slider, ID_SLIDER_STEPS);
    } else if (app.ifield == I_SHAPE && is_drawn_wave()) {
        ui_button(r, ui_tr(ROCKTRACK_DRAW_WAVE), UI_SECONDARY, ID_WAVE);
    }
}

static void draw_keys(struct rect r)
{
    char octave[8];
    bool mirrored = ui_mirror_pause();  /* as on a piano: lower to the left */
    struct rect down = rect_cut_left(&r, OCTAVE_WIDTH);
    struct rect up = rect_cut_right(&r, OCTAVE_WIDTH);

    rb->snprintf(octave, sizeof(octave), "OCT %d", touch_octave);
    touch_label(rect_cut_bottom(&down, 14), octave, ui_colors.text_dim);
    rect_cut_bottom(&up, 14);
    ui_icon_button(rect_inset(down, 1, 1), UI_ICON_MINUS, UI_SECONDARY,
                   ID_OCTAVE_DOWN);
    ui_icon_button(rect_inset(up, 1, 1), UI_ICON_PLUS, UI_SECONDARY,
                   ID_OCTAVE_UP);
    touch_piano(r, ID_PIANO, 0);
    ui_mirror_resume(mirrored);
}

static void sound_draw(void)
{
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };

    touch_bar(&screen);
    draw_name_row(rect_cut_top(&screen, NAME_HEIGHT));
    draw_pictures(rect_cut_top(&screen, PICTURES_HEIGHT));
    struct rect fields = rect_cut_top(&screen, FIELD_ROWS * FIELD_HEIGHT);
    for (int field = I_SRC; field < I_COUNT; field++)
        draw_field(field_area(fields, field), field);
    draw_control(rect_cut_top(&screen, ui_metrics.text + 38));
    rect_cut_top(&screen, 2);
    draw_keys(screen);
}

/* ---- events ---- */

static void choose_sound(int index)
{
    app.cur_ins = CLAMP(index + 1, 1, MAX(song.nins, 1));
    sound_audition();
}

static void draw_source_row(struct rect r, int index, bool focused)
{
    (void)focused;
    ui_text(r, ui_tr(source_names[index + 1]), ui_colors.text, UI_LEFT);
}

static void set_source(int index)
{
    if (!instr_current())
        return;
    sound_set_source(index + 1);        /* after SRC_SAMPLE */
    sound_audition();
}

static void choose_source(void)
{
    struct synth s;

    sound_synth(instr_current(), &s);
    touch_choose(&(struct touch_choice){
        .title = ui_tr(ROCKTRACK_CHOOSE_WAVE), .count = SRC_COUNT - 1,
        .selected = MAX(s.src - 1, 0), .draw_row = draw_source_row,
        .chosen = set_source,
    });
}

static bool sound_action(int id)
{
    switch (id) {
    case ID_PREVIOUS: choose_sound(app.cur_ins - 2); return true;
    case ID_NEXT: choose_sound(app.cur_ins); return true;
    case ID_NAME: touch_choose_sound(choose_sound); return true;
    case ID_WAVE: ui_push(&wave_screen); return true;
    case ID_SOURCE: choose_source(); return true;
    case ID_OCTAVE_DOWN: touch_change_octave(-1); return true;
    case ID_OCTAVE_UP: touch_change_octave(1); return true;
    default:
        if (id < ID_FIELDS)
            return false;
        app.ifield = id - ID_FIELDS;
        return true;
    }
}

static bool sound_event(const struct ui_event *event)
{
    if (touch_bar_event(event) || touch_piano_event(ID_PIANO, event))
        return true;
    if (event->type == UI_KEY_BACK) {
        touch_show_notes();
        return true;
    }
    if (event->type == UI_ACTIVATE && sound_action(event->target))
        return true;
    int before, min, max;
    if (!sound_field_value(app.ifield, &before, &min, &max))
        return false;
    if (!touch_slider_event(&slider, ID_SLIDER_STEPS, event))
        return false;
    if (slider.value != before)
        sound_field_set(app.ifield, slider.value);
    if (event->type == UI_ACTIVATE)
        sound_audition();
    return true;
}

static void sound_enter(void)
{
    app.view = VIEW_INSTR;
    if (app.ifield == I_TITLE)
        app.ifield = I_SRC;
}

const struct ui_screen sound_screen = {
    .name = "sound", .enter = sound_enter, .draw = sound_draw,
    .event = sound_event, .keep_awake = true,
};

/* ---- drawing a wave ---- */

enum { ID_WAVE_PIANO = 1 };

static struct rect wave_area;
static int last_step, last_level;       /* where the finger was */

static void wave_screen_draw(void)
{
    struct rect area = ui_screen_area();
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    uint8_t steps[WAVE_STEPS];

    ui_header(&area, ui_tr(ROCKTRACK_DRAW_WAVE), false);
    touch_piano(rect_cut_bottom(&screen, 80), ID_WAVE_PIANO, 0);
    rect_cut_bottom(&area, 80);
    wave_area = area;
    /* a whole number of pixels a step */
    wave_area.w = area.w / WAVE_STEPS * WAVE_STEPS;
    wave_area.x = (LCD_WIDTH - wave_area.w) / 2;
    if (!ui_visible(wave_area))
        return;
    ui_fill(wave_area, ui_colors.surface);
    synth_wave_get(&instr_current()->smp[0], steps);
    bool mirrored = ui_mirror_pause();
    for (int i = 0; i < WAVE_STEPS; i++) {
        struct rect bar = rect_column(wave_area, i, WAVE_STEPS, 0);
        int height = (steps[i] + 1) * bar.h / WAVE_LEVELS;
        ui_fill(rect_inset(rect_cut_bottom(&bar, height), 1, 0),
                ins_colour(app.cur_ins));
    }
    ui_mirror_resume(mirrored);
    ui_fill((struct rect){ wave_area.x, rect_mid_y(wave_area), wave_area.w,
                           1 }, ui_colors.outline);
}

/* A straight line of steps from where the finger was */
static void draw_to(int x, int y, bool is_first)
{
    uint8_t steps[WAVE_STEPS];
    int step = CLAMP((x - wave_area.x) * WAVE_STEPS / wave_area.w, 0,
                     WAVE_STEPS - 1);
    int level = CLAMP((rect_bottom(wave_area) - y) * WAVE_LEVELS /
                      wave_area.h, 0, WAVE_LEVELS - 1);

    if (is_first) {
        last_step = step;
        last_level = level;
    }
    synth_wave_get(&instr_current()->smp[0], steps);
    int distance = abs(step - last_step), way = step < last_step ? -1 : 1;
    for (int i = 0; i <= distance; i++)
        steps[last_step + i * way] =
            last_level + (level - last_level) * i / MAX(distance, 1);
    steps[step] = level;
    sound_draw_wave(steps);
    last_step = step;
    last_level = level;
    ui_redraw_rect(wave_area);
}

static bool wave_owns_drag(int x, int y)
{
    return rect_contains(wave_area, x, y);
}

static bool wave_event(const struct ui_event *event)
{
    if (touch_piano_event(ID_WAVE_PIANO, event))
        return true;
    if (!rect_contains(wave_area, event->start_x, event->start_y))
        return false;
    switch (event->type) {
    case UI_TOUCH_DOWN:
        undo_begin();
        draw_to(event->x, event->y, true);
        return true;
    case UI_TOUCH_DRAG:
        draw_to(event->x, event->y, false);
        return true;
    case UI_TOUCH_UP:
    case UI_TOUCH_TAP:
        undo_begin();
        sound_audition();
        return true;
    default:
        return false;
    }
}

const struct ui_screen wave_screen = {
    .name = "wave", .draw = wave_screen_draw, .event = wave_event,
    .owns_drag = wave_owns_drag, .keep_awake = true,
};
