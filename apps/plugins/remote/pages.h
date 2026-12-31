/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The pages of the remote control: what each button does and where it is */
#ifndef REMOTE_PAGES_H
#define REMOTE_PAGES_H

#include "lib/ui/ui.h"

enum page
{
    PAGE_SLIDES, PAGE_MEDIA, PAGE_MOUSE, PAGE_KEYS,
#if !UI_TOUCH
    PAGE_MORE,                  /* what five keys have no room for */
#endif
    PAGES
};

/* The computer or phone at the other end: each app has its own */
const char *remote_host_name(void);

/* The remote control, while connected; reports_begin() comes first */
extern const struct ui_screen remote_screen;

#endif /* REMOTE_PAGES_H */
