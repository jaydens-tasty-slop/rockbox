/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PLUGIN_UI_ORDER_H
#define PLUGIN_UI_ORDER_H

#include <stdbool.h>

/* The core draws a line as one that is read from the left: of an Arabic
 * sentence with a number in it, the end would be on the right. This gives the
 * line with its parts in the order that makes them come out right. It is valid
 * until the next call; a line without Arabic or Hebrew is given back as it
 * is. */
const char *ui_order_from_right(const char *line);

/* false in an app with ui_left_to_right.h */
extern const bool ui_has_right_to_left;

#endif
