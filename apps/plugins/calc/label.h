/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Short text with mathematical signs in it. The UI font has few of them, so
 * they are drawn; in a label each is one of these characters. */
#ifndef CALC_LABEL_H
#define CALC_LABEL_H

#include "lib/ui/ui.h"

#define SIGN_TIMES          "\001"
#define SIGN_DIVIDE         "\002"
#define SIGN_MINUS          "\003"
#define SIGN_PLUS           "\004"
#define SIGN_EQUALS         "\005"
#define SIGN_ROOT           "\006"
#define SIGN_CUBE_ROOT      "\007"
#define SIGN_PI             "\010"
#define SIGN_STORE          "\011"
#define SIGN_BACKSPACE      "\012"
#define SIGN_PLUS_MINUS     "\013"
#define SIGN_OHM            "\014"
#define LABEL_SIGNS         13          /* the characters below this */

/* What follows is raised, like a power, up to the next of these */
#define LABEL_RAISE         "\016"

int label_width(const char *label);
/* Centred vertically in r, like ui_text(), but not cut to fit */
void label_draw(struct rect r, const char *label, ui_color color,
                enum ui_align align);
/* Plain letters a pixel closer together, to fit a name on a narrow key */
void label_draw_tight(struct rect r, const char *text, ui_color color);
/* Centred, in the small font of the system: for a key much lower than the
 * user's font */
void label_draw_small(struct rect r, const char *label, ui_color color);
/* One sign alone, larger: for a key */
void label_draw_sign(struct rect r, char sign, int size, int thickness,
                     ui_color color);

/* The label for speech, added to `text`: its signs as those that the library
 * says, such as the multiplication sign of UTF-8 */
void label_add_words(char *text, size_t size, const char *label);

#endif
