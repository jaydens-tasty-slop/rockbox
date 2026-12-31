/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What usb_remote.c needs of the core, for usb_remote_test.c. The headers
 * beside this one all lead here. */
#ifndef FAKE_USB_H
#define FAKE_USB_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define HZ 100
#define TIME_BEFORE(a, b) ((a) - (b) < 0)
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define USB_DEVBSS_ATTR
extern long current_tick;
void sleep(int ticks);
int disable_irq_save(void);
void restore_irq(int level);

enum { USB_MODE_MASS_STORAGE, USB_MODE_CHARGE };
void usb_reconnect(void);
bool usb_inserted(void);

enum { DIR_OUT, DIR_IN };
enum { USB_CONTROL_ACK = 0 };
#include "usb_ch9.h"

int usb_drv_send_nonblocking(int endpoint, void *data, int length);
void usb_core_control_response(int ack, void *data, int length);
#endif
