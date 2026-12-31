/* SPDX-License-Identifier: GPL-2.0-or-later */
/* mpc (libmusepack) run from flash: the library's ICODE_ATTR/ICONST_ATTR/IBSS_ATTR
 * objects are in the arena (CODEC_XIP); no other hot sections yet. */
#define XIP_HOT_SECTIONS

#include "codec-xip.lds"
