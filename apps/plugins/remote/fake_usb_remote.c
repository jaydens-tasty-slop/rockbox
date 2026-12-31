/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "lib/ui/ui.h"
#include "fake_usb_remote.h"

/* The cable goes in after a while, and the computer needs a moment */
#define PLUGGED_AFTER   (5 * HZ)
#define READY_AFTER     (7 * HZ)

static long opened_at;

static void fake_open(void) { opened_at = *rb->current_tick; }
static void fake_close(void) { ui_log("usb closed"); }

static enum usb_remote_state fake_state(void)
{
    long since = *rb->current_tick - opened_at;

    return since < PLUGGED_AFTER ? USB_REMOTE_UNPLUGGED
         : since < READY_AFTER ? USB_REMOTE_WAITING : USB_REMOTE_UP;
}

static bool fake_key(uint8_t mods, uint8_t key)
{
    ui_log("usb key %02x+%02x", mods, key);
    return true;
}

static bool fake_media(uint16_t usage)
{
    ui_log("usb media %03x", usage);
    return true;
}

static bool fake_mouse(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel)
{
    ui_log("usb mouse %d %d,%d %d", buttons, dx, dy, wheel);
    return true;
}

const struct usb_remote_api *usb_remote_api(void)
{
    static const struct usb_remote_api api = {
        fake_open, fake_close, fake_state, fake_key, fake_media, fake_mouse,
    };

    return &api;
}
