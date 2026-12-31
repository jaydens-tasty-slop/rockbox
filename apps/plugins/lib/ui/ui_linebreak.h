/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where a line of text may end */
#ifndef PLUGIN_UI_LINEBREAK_H
#define PLUGIN_UI_LINEBREAK_H

/* `fits`: how many bytes of the UTF-8 text have room, whole characters and not
 * all of it. Returns how many go on the line: up to a space, or up to between
 * two characters if one is Chinese or Japanese. A word that is too long for a
 * line is broken where it has to be. */
int ui_line_break(const char *text, int fits);

#endif
