/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Numbers as the player's language writes them */
#ifndef PLUGIN_UI_NUMBER_SIGNS_H
#define PLUGIN_UI_NUMBER_SIGNS_H

/* Give a number its signs, in place: "-1,234.5" becomes "-1.234,5", or
 * "-1234,5" where a language has no sign between thousands. Call it in draw()
 * for what is drawn. A number that is kept or read again stays with the point.
 * One that is to be spoken does too: this changes nothing then. */
void ui_number_signs(char *number);

#endif
