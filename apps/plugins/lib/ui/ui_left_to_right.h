/* SPDX-License-Identifier: GPL-2.0-or-later */
/* For an app without room for a translation into Arabic or Hebrew: its one file
 * that includes this leaves ui_order.c out, 0.7 KB, and the app is in English
 * in languages that are read from the right. */
#ifndef PLUGIN_UI_LEFT_TO_RIGHT_H
#define PLUGIN_UI_LEFT_TO_RIGHT_H

#include "ui_order.h"

const bool ui_has_right_to_left = false;

/* So short that tools/plugin_texts.pl sees it, for its warning */
const char *ui_order_from_right(const char *line)
{
    return line;
}

#endif
