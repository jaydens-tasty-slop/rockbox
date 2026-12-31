/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What ui_lock.c uses of plugin.h */
#ifndef TEST_LOCK_PLUGIN_H
#define TEST_LOCK_PLUGIN_H

#include "../shapes/plugin.h"
#define HAVE_KEYLOCK_SCREEN_OFF

struct lock_api {
    volatile long *current_tick;
    void (*plugin_keeps_running_locked)(bool on);
    bool (*plugin_is_locked)(void);
};
extern const struct lock_api lock_api;
#define rb (&lock_api)

#endif
