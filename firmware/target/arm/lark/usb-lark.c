/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "config.h"
#include "system.h"
#include "power.h"
#include "usb.h"
#include "usb_core.h"
#include "usb_drv.h"
#include "devlog.h"

void usb_init_device(void)
{
    usb_drv_startup();
}

/* From the USB tick. VBUS is the DC5V input; a charger looks the same until
 * a host sends a request (USB_DETECT_BY_REQUEST). Dev builds keep USB off
 * unless the run asks for it: the dev cable is always plugged in. */
int usb_detect(void)
{
#ifdef LARK_DEV
    if (!dev_usb_enabled)
        return USB_EXTRACTED;
#endif
    return usb_drv_powered() ? USB_INSERTED : USB_EXTRACTED;
}

void usb_enable(bool on)
{
    if (on)
        usb_core_init();
    else
        usb_core_exit();
}
