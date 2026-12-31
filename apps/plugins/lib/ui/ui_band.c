/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The memory in which strips are composed (ui_bands.c). It is alone here so
 * that a plugin's own UI_STRIP_ROWS() takes its place. What a screen works out
 * as it draws is done again for each strip, which takes longer than the
 * pixels: fewer, higher strips are quicker. */
#include "ui_internal.h"

UI_STRIP_ROWS(24);
