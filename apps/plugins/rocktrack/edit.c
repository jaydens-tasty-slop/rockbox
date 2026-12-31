/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * RockTrack: what the pattern screens share: values as text, steps through
 * the song, changes to cells, marks and the clipboard.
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

static const char note_names[12][3] = {
    "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-",
};
static const char hexd[] = "0123456789ABCDEF";
static const char fx_chars[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const char vol_cmd[] = "-+DUSVPLRM";

/* ---- formatting ---- */

void fmt_note(char *b, int note)
{
    if (note == NOTE_OFF) {
        rb->strcpy(b, "OFF");
    } else if (note >= 1 && note <= 96) {
        b[0] = note_names[(note - 1) % 12][0];
        b[1] = note_names[(note - 1) % 12][1];
        b[2] = '0' + (note - 1) / 12;
        b[3] = 0;
    } else {
        rb->strcpy(b, "\x01\x01\x01");
    }
}

void fmt_hex2(char *b, int v)
{
    b[0] = hexd[(v >> 4) & 15];
    b[1] = hexd[v & 15];
    b[2] = 0;
}

void fmt_vol(char *b, int v)
{
    if (!v) {
        rb->strcpy(b, "\x01\x01");
    } else if (v >= 0x10 && v <= 0x50) {
        fmt_hex2(b, v - 0x10);
    } else if (v >= 0x60) {
        b[0] = vol_cmd[(v >> 4) - 6];
        b[1] = hexd[v & 15];
        b[2] = 0;
    } else {
        rb->strcpy(b, "??");
    }
}

void fmt_fx(char *b, int fx, int param)
{
    if (!fx && !param) {
        rb->strcpy(b, "\x01\x01\x01");
        return;
    }
    b[0] = fx_chars[fx % 36];
    fmt_hex2(b + 1, param);
}

void fmt_two(char *b, size_t len, const char *format, int first, int second)
{
    char numbers[2][12];

    rb->snprintf(numbers[0], sizeof(numbers[0]), "%d", first);
    rb->snprintf(numbers[1], sizeof(numbers[1]), "%d", second);
    ui_format(b, len, format, numbers[0], numbers[1]);
}

void describe_vol(char *b, size_t len, int v)
{
    static const ui_text_id commands[10] = {
        ROCKTRACK_VOLUME_SLIDE_DOWN_BY, ROCKTRACK_VOLUME_SLIDE_UP_BY,
        ROCKTRACK_FINE_VOLUME_DOWN_BY, ROCKTRACK_FINE_VOLUME_UP_BY,
        ROCKTRACK_VIBRATO_SPEED_BY, ROCKTRACK_VIBRATO_BY, ROCKTRACK_PAN_BY,
        ROCKTRACK_PAN_LEFT_BY, ROCKTRACK_PAN_RIGHT_BY, ROCKTRACK_GLIDE_BY,
    };
    if (!v)
        rb->strlcpy(b, ui_tr(ROCKTRACK_NO_VOLUME), len);
    else if (v >= 0x10 && v <= 0x50)
        rb->snprintf(b, len, ui_tr(ROCKTRACK_VOLUME_OF_64), v - 0x10);
    else if (v >= 0x60)
        rb->snprintf(b, len, ui_tr(commands[(v >> 4) - 6]), v & 15);
    else
        rb->strlcpy(b, ui_tr(ROCKTRACK_UNUSED_VALUE), len);
}

static void describe_arpeggio(char *b, size_t len, int x, int y)
{
    if (!x && !y)
        rb->strlcpy(b, ui_tr(ROCKTRACK_NO_EFFECT), len);
    else if (x == 4 && y == 7)
        rb->strlcpy(b, ui_tr(ROCKTRACK_ARPEGGIO_MAJOR), len);
    else if (x == 3 && y == 7)
        rb->strlcpy(b, ui_tr(ROCKTRACK_ARPEGGIO_MINOR), len);
    else
        fmt_two(b, len, ui_tr(ROCKTRACK_ARPEGGIO_BY), x, y);
}

static void describe_pan(char *b, size_t len, int p)
{
    char place[8];

    rb->snprintf(place, sizeof(place), "%s%d",
                 p < 128 ? "L" : p > 128 ? "R" : "", ABS(p - 128));
    rb->snprintf(b, len, ui_tr(ROCKTRACK_PAN_TO), place);
}

static void describe_fine_effect(char *b, size_t len, int x, int y)
{
    static const ui_text_id effects[16] = {
        ROCKTRACK_UNUSED, ROCKTRACK_FINE_SLIDE_UP_BY,
        ROCKTRACK_FINE_SLIDE_DOWN_BY, ROCKTRACK_GLISSANDO,
        ROCKTRACK_VIBRATO_WAVE, ROCKTRACK_FINETUNE, ROCKTRACK_LOOP_TIMES,
        ROCKTRACK_TREMOLO_WAVE, ROCKTRACK_UNUSED, ROCKTRACK_RETRIGGER_EVERY,
        ROCKTRACK_FINE_VOLUME_UP_BY, ROCKTRACK_FINE_VOLUME_DOWN_BY,
        ROCKTRACK_CUT_NOTE_AT, ROCKTRACK_DELAY_NOTE_BY, ROCKTRACK_REPEAT_ROW,
        ROCKTRACK_UNUSED,
    };

    if (x == 6 && !y)
        rb->strlcpy(b, ui_tr(ROCKTRACK_LOOP_START), len);
    else
        rb->snprintf(b, len, ui_tr(effects[x]), y);
}

void describe_fx(char *b, size_t len, int fx, int p)
{
    int x = p >> 4, y = p & 15, number = p;
    ui_text_id text;                    /* with one number, or none */

    switch (fx) {
    case 0: describe_arpeggio(b, len, x, y); return;
    case 1: text = ROCKTRACK_SLIDE_UP_BY; break;
    case 2: text = ROCKTRACK_SLIDE_DOWN_BY; break;
    case 3: text = ROCKTRACK_GLIDE_SPEED; break;
    case 4: fmt_two(b, len, ui_tr(ROCKTRACK_VIBRATO_BOTH), x, y); return;
    case 5: text = ROCKTRACK_GLIDE_AND_VOLUME; break;
    case 6: text = ROCKTRACK_VIBRATO_AND_VOLUME; break;
    case 7: fmt_two(b, len, ui_tr(ROCKTRACK_TREMOLO_BOTH), x, y); return;
    case 8: describe_pan(b, len, p); return;
    case 9: text = ROCKTRACK_START_SAMPLE_AT; number = p * 256; break;
    case 10:
        text = x ? ROCKTRACK_VOLUME_SLIDE_UP_BY
                 : ROCKTRACK_VOLUME_SLIDE_DOWN_BY;
        number = x ? x : y;
        break;
    case 11: text = ROCKTRACK_JUMP_TO; break;
    case 12: text = ROCKTRACK_SET_VOLUME_TO; number = MIN(p, 64); break;
    case 13: text = ROCKTRACK_NEXT_AT_ROW; number = x * 10 + y; break;
    case 14: describe_fine_effect(b, len, x, y); return;
    case 15:
        text = p >= 0x20 ? ROCKTRACK_TEMPO_TO : ROCKTRACK_SPEED_TO;
        break;
    case 16: text = ROCKTRACK_GLOBAL_VOLUME_TO; number = MIN(p, 64); break;
    case 17: text = ROCKTRACK_GLOBAL_VOLUME_SLIDE; break;
    case 20: text = ROCKTRACK_KEY_OFF_AT; break;
    case 21: text = ROCKTRACK_ENVELOPE_TO; break;
    case 25: text = ROCKTRACK_PAN_SLIDE; break;
    case 27: fmt_two(b, len, ui_tr(ROCKTRACK_RETRIGGER_BOTH), y, x); return;
    case 29:
        fmt_two(b, len, ui_tr(ROCKTRACK_TREMOR_BOTH), x + 1, y + 1);
        return;
    case 33:
        text = x == 1 ? ROCKTRACK_EXTRA_SLIDE_UP_BY
                      : ROCKTRACK_EXTRA_SLIDE_DOWN_BY;
        number = y;
        break;
    default: text = ROCKTRACK_UNKNOWN_EFFECT; break;
    }
    rb->snprintf(b, len, ui_tr(text), number);
}

/* ---- song positions ---- */

/* Step (ord, row) by d rows across order positions; false off the song. */
bool song_step(int *ord, int *row, int d)
{
    int o = *ord, r = *row;
    while (d > 0) {
        int rows = pattern_rows(o);
        if (r + d < rows) {
            r += d;
            d = 0;
        } else {
            d -= rows - r;
            if (++o >= song.nord)
                return false;
            r = 0;
        }
    }
    while (d < 0) {
        if (r + d >= 0) {
            r += d;
            d = 0;
        } else {
            d += r + 1;
            if (--o < 0)
                return false;
            r = pattern_rows(o) - 1;
        }
    }
    *ord = o;
    *row = r;
    return true;
}

void pattern_clamp(void)
{
    app.ord = CLAMP(app.ord, 0, song.nord - 1);
    app.row = CLAMP(app.row, 0, pattern_rows(app.ord) - 1);
    app.ch = CLAMP(app.ch, 0, song.nch - 1);
    app.field = CLAMP(app.field, F_GUTTER, F_PARAM);
}

static int cur_pat(void)
{
    return song.ord[app.ord];
}

bool pattern_in_mark(int ord, int row, int ch)
{
    if (!app.marking || ord != app.mark_ord)
        return false;
    int r0 = MIN(app.mark_row0, app.row), r1 = MAX(app.mark_row0, app.row);
    int c0 = MIN(app.mark_ch0, app.ch), c1 = MAX(app.mark_ch0, app.ch);
    return row >= r0 && row <= r1 && ch >= c0 && ch <= c1;
}

/* ---- editing ---- */

void pattern_set_cell(int pat, int row, int ch, const struct cell *v)
{
    struct cell *c = cell_w(pat, row, ch);
    if (!c) {
        app_message(ui_tr(ROCKTRACK_NO_MEMORY));
        return;
    }
    undo_cell(pat, row, ch, c, v);
    *c = *v;
    app_changed();
}

struct cell pattern_get_cell(int pat, int row, int ch)
{
    const struct cell *c = cell_at(pat, row, ch);
    struct cell v = { 0 };
    return c ? *c : v;
}

void pattern_move_rows(int d)
{
    int o = app.ord, r = app.row;
    if (app.marking) {
        app.row = CLAMP(app.row + d, 0, pattern_rows(app.ord) - 1);
        return;
    }
    if (!song_step(&o, &r, d)) {
        if (d > 0) {
            o = song.nord - 1;
            r = pattern_rows(o) - 1;
        } else {
            o = r = 0;
        }
    }
    app.ord = o;
    app.row = r;
}

int volume_index(int v)
{
    if (v >= 0x10 && v <= 0x50)
        return v - 0x10;
    if (v >= 0x60)
        return 65 + ((v >> 4) - 6) * 16 + (v & 15);
    return 64;
}

int volume_value(int i)
{
    if (i <= 64)
        return 0x10 + i;
    i -= 65;
    return ((i / 16) + 6) << 4 | (i % 16);
}

void pattern_note_off(void)
{
    struct cell e = pattern_get_cell(cur_pat(), app.row, app.ch);
    e.note = NOTE_OFF;
    e.ins = 0;
    undo_begin();
    pattern_set_cell(cur_pat(), app.row, app.ch, &e);
    undo_begin();
}

/* Insert (dir 1) or delete (dir -1) a row in the cursor's channel. */
void pattern_insert_row(int dir)
{
    int pat = cur_pat(), rows = song.pat[pat].rows;
    undo_begin();
    if (dir > 0) {
        for (int r = rows - 1; r > app.row; r--) {
            struct cell v = pattern_get_cell(pat, r - 1, app.ch);
            pattern_set_cell(pat, r, app.ch, &v);
        }
        struct cell z = { 0 };
        pattern_set_cell(pat, app.row, app.ch, &z);
    } else {
        for (int r = app.row; r < rows - 1; r++) {
            struct cell v = pattern_get_cell(pat, r + 1, app.ch);
            pattern_set_cell(pat, r, app.ch, &v);
        }
        struct cell z = { 0 };
        pattern_set_cell(pat, rows - 1, app.ch, &z);
    }
    undo_begin();
}

/* ---- marks and the clipboard ---- */

static struct {
    int w, h;
    struct cell *c;
} clip;

static void mark_rect(int *r0, int *r1, int *c0, int *c1)
{
    if (app.marking) {
        *r0 = MIN(app.mark_row0, app.row);
        *r1 = MAX(app.mark_row0, app.row);
        *c0 = MIN(app.mark_ch0, app.ch);
        *c1 = MAX(app.mark_ch0, app.ch);
    } else {                    /* no mark: the whole pattern */
        *r0 = 0;
        *r1 = pattern_rows(app.ord) - 1;
        *c0 = 0;
        *c1 = song.nch - 1;
    }
}

bool pattern_mark_op(int op)
{
    int pat = cur_pat(), r0, r1, c0, c1;
    mark_rect(&r0, &r1, &c0, &c1);
    if (op == MK_PASTE) {
        if (!clip.c) {
            app_message(ui_tr(ROCKTRACK_CLIPBOARD_EMPTY));
            return false;
        }
        undo_begin();
        if (app.marking) {
            app.row = r0;
            app.ch = c0;
        }
        for (int r = 0; r < clip.h; r++)
            for (int c = 0; c < clip.w; c++) {
                int rr = app.row + r, cc = app.ch + c;
                if (rr < song.pat[pat].rows && cc < song.nch)
                    pattern_set_cell(pat, rr, cc, &clip.c[r * clip.w + c]);
            }
        undo_begin();
        app.marking = false;
        return true;
    }
    if (op == MK_COPY || op == MK_CUT) {
        int w = c1 - c0 + 1, h = r1 - r0 + 1;
        pool_free(clip.c);
        clip.c = pool_alloc(w * h * sizeof(struct cell));
        if (!clip.c) {
            app_message(ui_tr(ROCKTRACK_NO_MEMORY));
            return false;
        }
        clip.w = w;
        clip.h = h;
        for (int r = 0; r < h; r++)
            for (int c = 0; c < w; c++)
                clip.c[r * w + c] = pattern_get_cell(pat, r0 + r, c0 + c);
        app_message_two(ui_tr(ROCKTRACK_COPIED), w, h);
        if (op == MK_COPY) {
            app.marking = false;
            return true;
        }
    }
    undo_begin();
    for (int c = c0; c <= c1; c++) {
        struct cell first = pattern_get_cell(pat, r0, c), last = pattern_get_cell(pat, r1, c);
        for (int r = r0; r <= r1; r++) {
            struct cell v = pattern_get_cell(pat, r, c);
            switch (op) {
            case MK_CUT:
            case MK_CLEAR:
                rb->memset(&v, 0, sizeof(v));
                break;
            case MK_UP1: case MK_DOWN1: case MK_UP12: case MK_DOWN12: {
                static const int8_t d[4] = { 1, -1, 12, -12 };
                if (v.note >= 1 && v.note <= 96)
                    v.note = CLAMP(v.note + d[op - MK_UP1], 1, 96);
                break;
            }
            case MK_INTERP:
                if (r1 > r0) {
                    int t = r - r0, n = r1 - r0;
                    if (first.vol >= 0x10 && first.vol <= 0x50 &&
                        last.vol >= 0x10 && last.vol <= 0x50)
                        v.vol = first.vol + (last.vol - first.vol) * t / n;
                    if (first.fx == last.fx && (first.fx || first.param))
                    {
                        v.fx = first.fx;
                        v.param = first.param +
                                  (last.param - first.param) * t / n;
                    }
                }
                break;
            case MK_SETINS:
                if (v.note && v.note != NOTE_OFF)
                    v.ins = app.cur_ins;
                break;
            }
            if (cell_at(pat, r, c) || !cell_empty(&v))
                pattern_set_cell(pat, r, c, &v);
        }
    }
    undo_begin();
    app.marking = false;
    return true;
}

