/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef USB_REMOTE_H
#define USB_REMOTE_H
/* The player as a USB keyboard, media remote and mouse, for a plugin
 * (firmware/usbstack/usb_remote.c, HAVE_USB_REMOTE). Only while it is open,
 * and then instead of storage, which would close the plugin: at any other
 * time a computer sees none of it. The senders are those of bt_remote.h. Any
 * thread, no interrupt. */
#include <stdbool.h>
#include <stdint.h>

enum usb_remote_state
{
    USB_REMOTE_UNPLUGGED,
    USB_REMOTE_WAITING,     /* a charger, or a computer that isn't ready */
    USB_REMOTE_UP,
};

/* Both reconnect if the cable is in, and may take a second */
void usb_remote_open(void);
/* Lets go of all that is held. The player only charges until the cable has
 * been out; then it means again what the user's setting says. */
void usb_remote_close(void);
enum usb_remote_state usb_remote_state(void);
bool usb_remote_is_open(void);  /* for the USB stack */

/* What is held from now on; false: not connected, or too many waiting: call
 * again. Keys are USB HID usages (keyboard page 0x07), 0: none; mods is the
 * boot keyboard's modifier byte. Media are consumer page 0x0c usages. */
bool usb_remote_key(uint8_t mods, uint8_t key);
bool usb_remote_media(uint16_t usage);
/* Movement since the last call; buttons (bit 0 left, 1 right, 2 middle)
 * are held until the next one. */
bool usb_remote_mouse(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel);

/* All of it for plugins, as rb->usb_remote (apps/plugin.c) */
struct usb_remote_api
{
    void (*open)(void);
    void (*close)(void);
    enum usb_remote_state (*state)(void);
    bool (*key)(uint8_t mods, uint8_t key);
    bool (*media)(uint16_t usage);
    bool (*mouse)(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel);
};

#endif /* USB_REMOTE_H */
