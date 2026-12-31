/* SPDX-License-Identifier: GPL-2.0-or-later */
/* rb->usb_remote, or in the simulator, which has no USB, one that logs what a
 * computer would get */
#ifndef FAKE_USB_REMOTE_H
#define FAKE_USB_REMOTE_H

#include "usb_remote.h"

#ifdef SIMULATOR
const struct usb_remote_api *usb_remote_api(void);
#else
#define usb_remote_api() (rb->usb_remote)
#endif

#endif /* FAKE_USB_REMOTE_H */
