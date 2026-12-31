/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What carries keys and mouse moves to the computer: USB (usb_remote.h) or
 * Bluetooth (bt_remote.h). Each call says what is held from now on; false:
 * not taken, call again. */
#ifndef REMOTE_SENDER_H
#define REMOTE_SENDER_H

#include <stdbool.h>
#include <stdint.h>

struct sender
{
    bool (*key)(uint8_t mods, uint8_t key);
    bool (*media)(uint16_t usage);
    bool (*mouse)(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel);
};

/* USB HID usages: keyboard page 0x07, a modifier in the high byte */
enum
{
    KEY_B           = 0x05,     /* hides a presentation's picture */
    KEY_W           = 0x1a,     /* makes it white */
    KEY_ESCAPE      = 0x29,
    KEY_F5          = 0x3e,     /* starts a presentation */
    KEY_F10         = 0x43,
    KEY_PAGE_UP     = 0x4b,
    KEY_PAGE_DOWN   = 0x4e,
    KEY_WINDOWS     = 0x0800,   /* a modifier alone */
};

/* Consumer page 0x0c */
enum
{
    MEDIA_NEXT          = 0xb5,
    MEDIA_PREVIOUS      = 0xb6,
    MEDIA_STOP          = 0xb7,
    MEDIA_PLAY_PAUSE    = 0xcd,
    MEDIA_MUTE          = 0xe2,
    MEDIA_VOLUME_UP     = 0xe9,
    MEDIA_VOLUME_DOWN   = 0xea,
};

#endif /* REMOTE_SENDER_H */
