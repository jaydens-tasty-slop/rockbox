/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * RockTrack: pictures of a pattern's notes, a sound's wave and its envelope.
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

void song_note_range(int *lo, int *hi)
{
    *lo = 96;
    *hi = 1;
    for (int p = 0; p < MAX_PAT; p++) {
        const struct pattern *pt = &song.pat[p];
        if (!pt->c)
            continue;
        for (int i = 0; i < pt->rows * song.nch; i++) {
            int n = pt->c[i].note;
            if (n >= 1 && n <= 96) {
                *lo = MIN(*lo, n);
                *hi = MAX(*hi, n);
            }
        }
    }
    if (*hi < *lo) {
        *lo = 37;
        *hi = 61;
    }
    if (*hi - *lo < 12)
        *hi = *lo + 12;
}

void pattern_sketch(int pat, int x, int y, int w, int h, int ch, int lo,
                    int hi)
{
    const struct pattern *pt = &song.pat[pat];
    fill(x, y, w, h, colour[C_PANEL]);
    if (!pt->c || w < 2)
        return;
    int rows = pt->rows;
    for (int r = 0; r < rows; r++) {
        const struct cell *c = &pt->c[r * song.nch + ch];
        if (c->note < 1 || c->note > 96)
            continue;
        int px = x + r * w / rows;
        int py = y + h - 1 - (c->note - lo) * (h - 1) / (hi - lo);
        int len = MAX(1, w / rows);
        fill(px, CLAMP(py, y, y + h - 1), len, 1,
             eng_mute[ch] ? colour[C_DIM] : ins_colour(c->ins));
    }
}

void wave_draw(int x, int y, int w, int h)
{
    const struct instr *in = instr_current();
    fill(x, y, w, h, colour[C_PANEL]);
    hline(x, x + w - 1, y + h / 2, colour[C_LINE]);
    if (!in || !in->nsmp || !in->smp[0].data || !in->smp[0].len)
        return;
    const struct sample *sm = &in->smp[0];
    unsigned c = ins_colour(app.cur_ins);
    uint32_t n = sm->loop && sm->llen <= 256 ? sm->llen : sm->len;
    uint32_t base = sm->loop && sm->llen <= 256 ? sm->lstart : 0;
    int prev = -1;
    for (int i = 0; i < w; i++) {
        uint32_t a = base + (uint64_t)i * n / w;
        uint32_t b = base + (uint64_t)(i + 1) * n / w;
        if (b <= a)
            b = a + 1;
        int lo = 32767, hi = -32768;
        for (uint32_t k = a; k < b && k < sm->len; k++) {
            int v = sm->bits16 ? ((int16_t *)sm->data)[k]
                               : ((int8_t *)sm->data)[k] << 8;
            lo = MIN(lo, v);
            hi = MAX(hi, v);
        }
        int y0 = y + h / 2 - hi * (h / 2 - 1) / 32768;
        int y1 = y + h / 2 - lo * (h / 2 - 1) / 32768;
        if (prev >= 0) {
            y0 = MIN(y0, prev);
            y1 = MAX(y1, prev);
        }
        vline(x + i, y0, y1, c);
        prev = (y0 + y1) / 2;
    }
}

void envelope_draw(int x, int y, int w, int h)
{
    const struct instr *in = instr_current();
    fill(x, y, w, h, colour[C_PANEL]);
    if (!in)
        return;
    const struct env *e = &in->venv;
    if (!(e->flags & ENV_ON) || e->n < 1) {
        hline(x, x + w - 1, y + 1, colour[C_VOL]);
        return;
    }
    int span = MAX(e->x[e->n - 1], 32);
    int px = x, py = y + h - 1 - e->y[0] * (h - 2) / 64;
    for (int i = 1; i < e->n; i++) {
        int nx = x + e->x[i] * (w - 1) / span;
        int ny = y + h - 1 - e->y[i] * (h - 2) / 64;
        /* line from (px,py) to (nx,ny), one pixel per column */
        for (int cx = px; cx <= nx; cx++) {
            int cy = nx == px ? ny : py + (ny - py) * (cx - px) / (nx - px);
            pixel(cx, cy, colour[C_VOL]);
        }
        px = nx;
        py = ny;
    }
    if (e->flags & ENV_SUS && e->sus < e->n) {
        int sx = x + e->x[e->sus] * (w - 1) / span;
        vline(sx, y, y + h - 1, colour[C_DIM]);
    }
}

