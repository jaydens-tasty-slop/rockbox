/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TUNES_STRIP_H
#define TUNES_STRIP_H

#include "format.h"

/* The strip's cells are targets first_id + channel, and so is what is below
 * them as far as `touch_height` */
struct channel_strip strip_place(const struct format *format, struct rect area,
                                 int touch_height);
void strip_draw(const struct format *format,
                const struct channel_strip *strip,
                const struct moment *moment, int first_id);
struct rect strip_cell(const struct channel_strip *strip, int channel);
/* A finger or a key moves to other channels; true: the event was used */
bool strip_event(const struct ui_event *event, int first_id);
bool strip_owns_drag(int x, int y);
void strip_to_start(void);

/* A colour of its own for each of twelve channels, then again */
ui_color channel_color(int channel);

#endif
