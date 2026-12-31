/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * RockTrack: the instrument screen. Synth source, ADSR, volume, pan,
 * tuning and vibrato in a two-column grid, with the waveform and the
 * envelope drawn as they change.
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
#include "rt.h"

static bool drawing;
static int draw_step;

/* ---- drawing ---- */

/* The step being drawn in a drawn wave */
static void draw_step_cursor(int x, int y, int w, int h)
{
    int sx = x + draw_step * w / 32;
    uint8_t steps[32];
    fill(sx, y, MAX(1, w / 32), h, colour[C_CURROW]);
    synth_wave_get(&instr_current()->smp[0], steps);
    int vy = y + h - 1 - steps[draw_step] * (h - 1) / 15;
    fill(sx, vy, MAX(1, w / 32), 1, colour[C_CURSOR]);
}

void instr_draw(void)
{
    int line = fnt.line, head_h = line + 1;
    int foot_y = LCD_HEIGHT - line - 1;
    int ty = (line - fnt.h) / 2;
    fill(0, 0, LCD_WIDTH, LCD_HEIGHT, colour[C_BG]);
    header_draw(0, head_h);

    /* title */
    int y = head_h + 1;
    const struct instr *in = instr_current();
    char b[40];
    rb->snprintf(b, sizeof(b), "\x06 %02X %s \x07", app.cur_ins,
                 in ? in->name : "(empty)");
    if (app.ifield == I_TITLE)
        fill(0, y, LCD_WIDTH, line, colour[C_CURROW]);
    fill(2, y + ty, fnt.w - 1, fnt.h, ins_colour(app.cur_ins));
    text(2 + fnt.w + 1, y + ty, b, app.ifield == I_TITLE ? colour[C_ACCENT]
                                                         : colour[C_TEXT]);
    y += line + 1;

    /* pictures and the grid share what is left */
    int grid_rows = 7;
    int pics_h = foot_y - y - grid_rows * line - 2;
    int wave_h = MAX(8, pics_h * 3 / 5), env_h = MAX(6, pics_h - wave_h - 2);
    wave_draw(2, y, LCD_WIDTH - 4, wave_h);
    if (drawing)
        draw_step_cursor(2, y, LCD_WIDTH - 4, wave_h);
    y += wave_h + 2;

    for (int f = I_SRC; f < I_COUNT; f++) {
        int col = (f - I_SRC) % 2, row = (f - I_SRC) / 2;
        int x = 2 + col * (LCD_WIDTH / 2);
        int fy = y + row * line;
        char label[8], value[24];
        sound_field_text(f, label, value, sizeof(value));
        bool sel = app.ifield == f && !drawing;
        text(x, fy + ty, label, colour[C_GUTTER]);
        int vx = x + 7 * fnt.w;
        if (vx + text_width(value) > x + LCD_WIDTH / 2 - 2)
            vx = x + LCD_WIDTH / 2 - 2 - text_width(value);
        if (sel)
            fill(vx - 1, fy + ty - 1, text_width(value) + 1, fnt.h + 2,
                 colour[C_CURSOR]);
        text(vx, fy + ty, value, sel ? colour[C_CURTEXT] : colour[C_TEXT]);
    }
    y += grid_rows * line + 1;
    envelope_draw(2, y, LCD_WIDTH - 4, env_h);

    status_draw(foot_y, drawing ? "\x06\x07 step, \x04\x05 level, \x0b done"
                                : sound_field_help(app.ifield));
    if (app.hint && input_select_held() && !drawing) {
        if (app.ifield == I_TITLE)
            card_draw(-1, head_h + line, "", "", "PREV", "NEXT");
        else
            card_draw(-1, foot_y - 3 * line, "+BIG", "-BIG", "-1", "+1");
    }
}

/* ---- editing ---- */

static void edit(int dir)
{
    static const int big[4] = { 1, -1, 0, 0 }, small[4] = { 0, 0, -1, 1 };
    /* what Left/Right and Up/Down add */
    static const struct { uint8_t fine, coarse; } steps[I_COUNT] = {
        [I_SHAPE] = { 1, 4 }, [I_LEN] = { 1, 4 },
        [I_ATK] = { 1, 4 }, [I_DEC] = { 1, 4 }, [I_SUS] = { 1, 4 },
        [I_REL] = { 1, 4 }, [I_VOL] = { 1, 8 }, [I_PAN] = { 8, 32 },
        [I_TRN] = { 1, 12 }, [I_FINE] = { 1, 16 }, [I_VDEPTH] = { 1, 4 },
        [I_VRATE] = { 1, 8 }, [I_VSWEEP] = { 1, 16 },
    };
    int d1 = small[dir], d2 = big[dir], value, min, max;
    if (app.ifield == I_TITLE) {
        app.cur_ins = CLAMP(app.cur_ins + d1 + d2, 1, MAX(1, song.nins));
        return;
    }
    if (!instr_current())
        return;
    struct synth s;
    sound_synth(instr_current(), &s);
    if (app.ifield == I_SRC) {
        int src = s.src;
        do
            src = (src + d1 + d2 + SRC_COUNT) % SRC_COUNT;
        while (src == SRC_SAMPLE);
        sound_set_source(src);
        return;
    }
    if (!sound_field_value(app.ifield, &value, &min, &max))
        return;
    if (app.ifield == I_SHAPE && s.src == SRC_NOISE)
        value = !value;             /* either way is the other mode */
    else if (app.ifield == I_SHAPE && synth_is_drum(s.src))
        value += d1 + d2 * 12;
    else
        value += d1 * steps[app.ifield].fine +
                 d2 * steps[app.ifield].coarse;
    sound_field_set(app.ifield, CLAMP(value, min, max));
}

static void draw_event(const struct ev *ev)
{
    struct instr *in = instr_current();
    uint8_t steps[32];
    if (!in || !in->nsmp || !in->smp[0].data)
        return;
    synth_wave_get(&in->smp[0], steps);
    switch (ev->type) {
    case EV_MOVE:
    case EV_EDIT:
        if (ev->dir == DIR_LEFT)
            draw_step = (draw_step + 31) % 32;
        else if (ev->dir == DIR_RIGHT)
            draw_step = (draw_step + 1) % 32;
        else {
            int v = steps[draw_step] + (ev->dir == DIR_UP ? 1 : -1);
            steps[draw_step] = CLAMP(v, 0, 15);
            if (!ev->rep)
                undo_begin();
            sound_draw_wave(steps);
        }
        break;
    case EV_TAP:
    case EV_BACK:
    case EV_MENU:
        drawing = false;
        break;
    case EV_EDIT_END:
        undo_begin();
        sound_audition();
        break;
    case EV_DOUBLE:
        app_play_toggle();
        break;
    }
}

void instr_event(const struct ev *ev)
{
    if (drawing) {
        draw_event(ev);
        return;
    }
    switch (ev->type) {
    case EV_MOVE:
        if (app.ifield == I_TITLE) {
            if (ev->dir == DIR_DOWN)
                app.ifield = I_SRC;
            else if (ev->dir == DIR_LEFT || ev->dir == DIR_RIGHT)
                app.cur_ins = CLAMP(app.cur_ins +
                                    (ev->dir == DIR_RIGHT ? 1 : -1),
                                    1, MAX(1, song.nins));
        } else {
            int f = app.ifield - I_SRC;
            switch (ev->dir) {
            case DIR_UP: f -= 2; break;
            case DIR_DOWN: f += 2; break;
            case DIR_LEFT: f -= 1; break;
            case DIR_RIGHT: f += 1; break;
            }
            app.ifield = f < 0 ? I_TITLE : MIN(f + I_SRC, I_COUNT - 1);
        }
        break;
    case EV_WHEEL:
        app.ifield = CLAMP(app.ifield + (ev->dir == DIR_UP ? -1 : 1),
                           I_TITLE, I_COUNT - 1);
        break;
    case EV_EDIT:
        edit(ev->dir);
        if (!ev->rep && app.ifield != I_TITLE)
            sound_audition();
        break;
    case EV_EDIT_END:
        undo_begin();
        eng_release(0);
        break;
    case EV_TAP: {
        struct synth s;
        sound_synth(instr_current(), &s);
        if (app.ifield == I_TITLE) {
            if (instr_current())
                instr_rename();
            else
                instr_op(0);
            app.dirty = true;
        } else if (app.ifield == I_SHAPE && s.src == SRC_WAVE) {
            drawing = true;
        } else {
            sound_audition();
        }
        break;
    }
    case EV_DOUBLE:
        app_play_toggle();
        break;
    case EV_BACK:
        app_hub();
        break;
    }
}
