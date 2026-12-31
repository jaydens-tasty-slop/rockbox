/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * RockTrack: changes to the order of patterns and the number of channels.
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

static bool channel_used(int ch)
{
    for (int p = 0; p < MAX_PAT; p++)
        for (int r = 0; r < song.pat[p].rows; r++)
            if (!cell_empty(cell_at(p, r, ch)))
                return true;
    return false;
}

/* false: nothing changed, because a channel that would go has notes */
bool song_change_channels(int n)
{
    for (int ch = song.nch - 1; ch >= n; ch--)
        if (channel_used(ch)) {
            app_message(ui_tr(ROCKTRACK_CHANNEL_HAS_NOTES), ch + 1);
            return false;
        }
    if (!song_set_channels(n))
        app_message(ui_tr(ROCKTRACK_NO_MEMORY));
    undo_clear();       /* cell undo entries refer to the old layout */
    return true;
}

/* Another pattern at a position */
void order_set_pattern(int pos, int pat)
{
    pat = CLAMP(pat, 0, MAX_PAT - 1);
    undo_order(U_ORDER, pos, song.ord[pos], pat);
    eng_lock();
    song.ord[pos] = pat;
    eng_unlock();
}

static void pattern_copied(int from, int to)
{
    char text[64], numbers[2][4];

    fmt_hex2(numbers[0], from);
    fmt_hex2(numbers[1], to);
    ui_format(text, sizeof(text), ui_tr(ROCKTRACK_PATTERN_COPIED), numbers[0],
              numbers[1]);
    app_message("%s", text);
}

void songview_op(int op)
{
    int pos = MAX(app.sline, 0);
    undo_begin();
    switch (op) {
    case 0:                                     /* insert: same pattern */
        if (order_insert(pos + 1, song.ord[pos])) {
            undo_order(U_ORDINS, pos + 1, 0, song.ord[pos + 1]);
            app.sline = pos + 1;
        }
        break;
    case 1:                                     /* delete */
        if (song.nord > 1) {
            undo_order(U_ORDDEL, pos, song.ord[pos], 0);
            order_delete(pos);
            app.sline = MIN(pos, song.nord - 1);
        }
        break;
    case 2:                                     /* clone */
    case 3: {                                   /* new empty */
        int p = pattern_unused();
        if (p < 0) {
            app_message(ui_tr(ROCKTRACK_NO_FREE_PATTERN));
            break;
        }
        int src = song.ord[pos];
        song.pat[p].rows = op == 2 ? song.pat[src].rows : cfg.newrows;
        if (op == 2 && song.pat[src].c) {
            if (!pattern_alloc(p)) {
                app_message(ui_tr(ROCKTRACK_NO_MEMORY));
                break;
            }
            rb->memcpy(song.pat[p].c, song.pat[src].c,
                       song.pat[src].rows * song.nch * sizeof(struct cell));
        }
        if (order_insert(pos + 1, p)) {
            undo_order(U_ORDINS, pos + 1, 0, p);
            app.sline = pos + 1;
            if (op == 2)
                pattern_copied(src, p);
            else
                app_message(ui_tr(ROCKTRACK_PATTERN_ADDED), p);
        }
        break;
    }
    }
    undo_begin();
    app_changed();
}

