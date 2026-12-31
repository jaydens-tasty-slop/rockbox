/* SPDX-License-Identifier: GPL-2.0-or-later */
/* For an app that fills a small plugin buffer: include this in its main
 * file, below the other headers. The linker then takes this instead of
 * np_sheet.c (5.4 KB), and the pull from the top edge does nothing. */
#ifndef PLUGIN_LIB_NP_SHEET_NONE_H
#define PLUGIN_LIB_NP_SHEET_NONE_H

#include "plugin.h"
#include "np_sheet.h"

#if defined(HAVE_TOUCH_GESTURES) && PLUGIN_BUFFER_SIZE <= 0x20000 && \
    !defined(HAVE_SHARED_CODEC_PLUGIN_BUFFER)
enum np_sheet_result np_sheet_run(const struct np_sheet_cfg *cfg)
{
    (void)cfg;
    return NP_SHEET_CLOSED;
}
#endif

#endif
