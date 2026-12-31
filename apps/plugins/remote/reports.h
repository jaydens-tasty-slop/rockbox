/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What goes to the computer. USB and Bluetooth take a few reports at a
 * time and may refuse one; a release that got lost would leave a key pressed over there.
 * So everything waits here, in order, until it has been taken. */
#ifndef REMOTE_REPORTS_H
#define REMOTE_REPORTS_H

#include <stdbool.h>
#include <stdint.h>
#ifndef REMOTE_NATIVE_TEST
#include "plugin.h"
#endif
#include "sender.h"

enum report_kind { REPORT_NONE, REPORT_KEY, REPORT_MEDIA, REPORT_BUTTONS };
enum { MOUSE_LEFT = 1, MOUSE_RIGHT = 2 };

/* Forget what waits: at the start of every connection */
void reports_begin(const struct sender *sender);
/* Pressed and let go. Dropped as a whole when too many wait. */
void reports_tap(enum report_kind kind, uint16_t code);
/* The mouse buttons held from now on */
void reports_hold(uint8_t buttons);
void reports_move(int dx, int dy);
void reports_scroll(int lines);
bool reports_waiting(void);
/* Often, while connected */
void reports_send(void);
/* Lets go of everything, and waits until that has been taken; half a second
 * at most. Before the connection is closed. */
void reports_finish(void);

#endif /* REMOTE_REPORTS_H */
