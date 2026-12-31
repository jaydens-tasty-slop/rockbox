/* SPDX-License-Identifier: GPL-2.0-or-later */
/* YP3-T28M: the yp3 target (SL6801 and its drivers) on a board with a
 * 240x320 touch panel and three keys, in its own build. Its settings are
 * the YP3's with this board's YP3_VARIANT_T28M blocks (yp3.h); code for
 * the yp3 target checks YP3_SL6801, and build rules find YP3_SL6801 in
 * this target's name. */
#define YP3_SL6801
#define YP3_VARIANT_T28M
/* The dev shell's `help` lists names only: its usage texts take 1 KB of a
 * dev build's flash, which is nearly full */
#define DEV_HELP_NAMES
#include "config/yp3.h"
