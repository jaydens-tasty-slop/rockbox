/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Keybox's screens need on top of ../plugin.h */
#ifndef TEST_KEYBOX_PLUGIN_H
#define TEST_KEYBOX_PLUGIN_H

#include "../plugin.h"

#define HAVE_NO_VOICE
#define PLUGIN_HEADER
#ifndef TIME_AFTER
#define TIME_AFTER(a, b) ((long)((b) - (a)) < 0)
#endif

typedef uint16_t fb_data;
enum plugin_status { PLUGIN_OK, PLUGIN_USB_CONNECTED, PLUGIN_POWEROFF,
                     PLUGIN_GOTO_WPS, PLUGIN_GOTO_ROOT };
enum plugin_status plugin_start(const void *parameter);

#endif
