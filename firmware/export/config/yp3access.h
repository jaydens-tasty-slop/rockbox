/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The YP3 family for blind users, in its own build: a one-bit framebuffer
 * (white on black) and speech in the RAM it frees. Its settings are the
 * YP3's with the YP3_ACCESSIBLE blocks of yp3.h; code for the yp3 target
 * checks YP3_SL6801, and build rules find YP3_SL6801 in this target's
 * name. */
#define YP3_SL6801
#define YP3_ACCESSIBLE
/* Clips come from the card, and the voice file has the words of the plugins
 * too (english.lang) */
#define HAVE_SPOKEN_WORDS
#include "config/yp3.h"
