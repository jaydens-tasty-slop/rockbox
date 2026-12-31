/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef BT_REMOTE_H
#define BT_REMOTE_H
/* The player as a Bluetooth keyboard, media remote and mouse for a computer,
 * phone or TV (firmware/bluetooth/remote.c, HAVE_BT_REMOTE). While it is open
 * it is the one use of Bluetooth: no headset, controller or player link.
 * Any thread, no interrupt. */
#include <stdbool.h>
#include <stdint.h>
#include "bluetooth.h"

enum bt_remote_state
{
    BT_REMOTE_CLOSED,
    BT_REMOTE_OPEN,         /* can be found, paired and connected to */
    BT_REMOTE_CONNECTING,
    BT_REMOTE_UP,           /* keys arrive */
};

/* Be found as a keyboard called `name`. False: Bluetooth is off or in use. */
bool bt_remote_open(const char *name);
/* Disconnects, dropping reports that still wait; takes up to about 2 s */
void bt_remote_close(void);
enum bt_remote_state bt_remote_state(void);

/* The hosts paired so far, latest first (bt_forget() removes one), and a
 * call to one of them; hosts may also connect by themselves. */
int bt_remote_hosts(struct bt_device *devs, int max);
bool bt_remote_connect(const bt_addr_t *addr);

/* What is held from now on; false: not connected, or too many waiting.
 * Keys are USB HID usages (keyboard page 0x07), 0: none; mods is the boot
 * keyboard's modifier byte. Media are consumer page 0x0c usages. */
bool bt_remote_key(uint8_t mods, uint8_t key);
bool bt_remote_media(uint16_t usage);
/* Movement since the last call; buttons (bit 0 left, 1 right, 2 middle)
 * are held until the next one. */
bool bt_remote_mouse(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel);

#define BT_REMOTE_KEY_ENTER     0x28
#define BT_REMOTE_KEY_ESC       0x29
#define BT_REMOTE_KEY_B         0x05    /* blanks a presentation */
#define BT_REMOTE_KEY_F5        0x3e    /* starts one */
#define BT_REMOTE_KEY_PAGE_UP   0x4b
#define BT_REMOTE_KEY_PAGE_DOWN 0x4e
#define BT_REMOTE_KEY_RIGHT     0x4f
#define BT_REMOTE_KEY_LEFT      0x50
#define BT_REMOTE_KEY_DOWN      0x51
#define BT_REMOTE_KEY_UP        0x52
#define BT_REMOTE_NEXT          0x00b5
#define BT_REMOTE_PREVIOUS      0x00b6
#define BT_REMOTE_PLAY_PAUSE    0x00cd
#define BT_REMOTE_MUTE          0x00e2
#define BT_REMOTE_VOLUME_UP     0x00e9
#define BT_REMOTE_VOLUME_DOWN   0x00ea

/* All of it for plugins, as rb->bt_remote, with what they need besides to get
 * Bluetooth ready. The table is in apps/plugin.c. */
struct bt_remote_api
{
    bool (*set_power)(bool on);         /* the setting; false: it failed */
    enum bt_status (*status)(void);
    void (*disconnect)(void);           /* a headset or a controller */
    bool (*forget)(const bt_addr_t *addr);

    bool (*open)(const char *name);
    void (*close)(void);
    enum bt_remote_state (*state)(void);
    int (*hosts)(struct bt_device *devs, int max);
    bool (*connect)(const bt_addr_t *addr);
    bool (*key)(uint8_t mods, uint8_t key);
    bool (*media)(uint16_t usage);
    bool (*mouse)(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel);
};

#endif /* BT_REMOTE_H */
