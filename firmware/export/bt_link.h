/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef BT_LINK_H
#define BT_LINK_H
/* A data link to another player over Bluetooth (firmware/bluetooth/link.c):
 * one reliable L2CAP channel that carries whole messages in order. It is
 * the one link: not together with a headset, a controller or a file
 * transfer. player-link-bt.c makes the plugins' player_link of it.
 *
 * Messages are pulled, not queued here: the stack asks for the next one
 * when the controller has room. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "bluetooth.h"

#define BT_LINK_MESSAGE_MAX 396     /* bytes, with the caller's own headers */
#define BT_LINK_SERVICE_MAX 15      /* characters of a service's name */

enum bt_link_state
{
    BT_LINK_CLOSED,
    BT_LINK_OPEN,           /* can be found and called */
    BT_LINK_CALLING,        /* bt_link_connect(), or a call is being taken */
    BT_LINK_UP,
};

enum bt_link_end
{
    BT_LINK_END_LOCAL,      /* bt_link_disconnect(), bt_link_close() */
    BT_LINK_END_PEER,       /* the other player closed it */
    BT_LINK_END_LOST,       /* out of range, or it stopped answering */
    BT_LINK_END_NO_ANSWER,  /* the call failed */
};

struct bt_link_peer
{
    bt_addr_t addr;
    char name[BT_NAME_MAX];
    int8_t rssi;            /* dBm, 0: not known */
};

/* Called from the Bluetooth thread: they may take a mutex for a moment, but
 * must not wait for anything else, nor call bt_link_*() except
 * bt_link_kick(). No interrupt calls them. */
struct bt_link_callbacks
{
    void (*up)(const struct bt_link_peer *peer, bool caller);
    void (*down)(enum bt_link_end why);
    /* One whole message; data is only valid during the call */
    void (*receive)(const void *data, size_t size);
    /* Write the next message to send to buf (max BT_LINK_MESSAGE_MAX) and
     * return its size, 0: nothing now */
    size_t (*next)(void *buf, size_t max);
};

/* Any thread, no interrupt. cb must stay valid until bt_link_close(). */

/* Be found under `name` by those that open the same service, and take
 * their calls. False: Bluetooth is off, or the link is in use. */
bool bt_link_open(const char *service, const char *name,
                  const struct bt_link_callbacks *cb);
void bt_link_close(void);       /* waits until no callback can come */

/* About 5 s; finds only players with the same service open */
bool bt_link_search(bool start);
bool bt_link_searching(void);
int bt_link_found(struct bt_link_peer *peers, int max);

/* up() or down(BT_LINK_END_NO_ANSWER) follows, the latter after up to 5 s.
 * An address from before works without a search. */
bool bt_link_connect(const bt_addr_t *addr);
void bt_link_disconnect(void);  /* down(BT_LINK_END_LOCAL) follows */

enum bt_link_state bt_link_state(void);
void bt_link_kick(void);        /* next() has something again */
int bt_link_in_flight(void);    /* taken from next(), not yet delivered */

#endif /* BT_LINK_H */
