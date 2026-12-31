/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "at_poweroff.h"

static void (*save_now)(void);

static void switching_off(unsigned short id, void *data)
{
    (void)id;
    (void)data;
    save_now();
}

void at_poweroff(void (*save)(void))
{
    save_now = save;
    if (save)
        rb->add_event(SYS_EVENT_POWEROFF, switching_off);
    else
        rb->remove_event(SYS_EVENT_POWEROFF, switching_off);
}
