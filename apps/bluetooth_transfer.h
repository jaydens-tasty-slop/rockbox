/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef BLUETOOTH_TRANSFER_H
#define BLUETOOTH_TRANSFER_H
/* Files received and sent over Bluetooth (bluetooth.h, bt_file_*,
 * bt_push_*) */
#include <stdbool.h>
#include "bluetooth.h"

/* SYS_BT_FILE_OFFER (default_event_handler): ask about the offered file,
 * then show it arriving; returns once no offer is left (at once while
 * one is already on screen) */
void bluetooth_file_event(void);

/* Send via Bluetooth (the file browser): a file or a folder's files to a
 * device picked from the paired ones, Bluetooth powered on for it if need
 * be */
void bluetooth_send(const char *path);

/* Send a file or a folder's files to dev, with their progress */
void bluetooth_send_to(const struct bt_device *dev, const char *path);

/* A paired device to send to; false if none was picked
 * (apps/menus/bluetooth_menu.c) */
bool bluetooth_pick_device(struct bt_device *dev);

#endif /* BLUETOOTH_TRANSFER_H */
