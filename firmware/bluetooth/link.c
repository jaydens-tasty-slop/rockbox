/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A data link between two players (bt_link.h): while it is open the player
 * can be found, with a UUID made of the service's name in its inquiry
 * response, and takes calls from other players on an L2CAP channel whose
 * PSM comes from that name too. Each side's first message is a hello with
 * its name; whole messages of the callers follow. The players pair for the
 * one link only: no key is kept, so no headset's is pushed out.
 *
 * The controllers deliver without a loss, but the RX ring overflows when
 * something keeps the thread from it, and basic mode L2CAP can't hold the
 * other side back. So each message begins with how many bytes of the ring
 * its sender has read since the hellos, and nobody has more than LINK_UNREAD
 * on their way. A message of that count alone only tells it.
 *
 * bt->dl.cb is set while it is open; bt->dl.mine while the ACL link
 * belongs to it, which may outlast that by the time it takes to close. */
#include "config.h"
#include <string.h>
#include "system.h"
#include "crc32.h"
#include "string-extra.h"
#include "bt.h"

#define LINK_WINDOW     3       /* messages with the controller at once: few,
                                 * so that a new one does not wait long */
#define SETUP_WAIT      (10 * HZ)   /* connected, but no channel or hello */
#define CLOSE_WAIT      (5 * HZ)    /* bt_link_close(), for the thread */
#define HELLO_VERSION   2
#define LINK_HDR        4       /* the count; the message stays aligned */
/* A message of n bytes in the RX ring (bt.c), rounded up */
#define LINK_COST(n)    ((n) + LINK_HDR + BT_HDR + 4)
#define LINK_UNREAD     1400    /* the same on every player */

/* beside it: what a message leaves empty at the ring's end, and events */
_Static_assert(LINK_UNREAD + LINK_COST(BT_LINK_MESSAGE_MAX) + 200 <= BT_RX_RING,
               "the RX ring is too small for the player link");
_Static_assert(BT_HDR + LINK_HDR + BT_LINK_MESSAGE_MAX <= BT_TX_SIZE,
               "the player link's messages are longer than the thread's PDUs");

/* Random (version 4) UUID, least significant byte first; the service's CRC
 * takes the first four bytes */
static const uint8_t uuid_base[16] = {
    0x00, 0x00, 0x00, 0x00, 0x5c, 0x1f, 0x93, 0xa7,
    0x6d, 0x4e, 0x2b, 0x81, 0x3a, 0xe4, 0x90, 0xd6
};

/* Thread */

const uint8_t *link_uuid(void)
{
    return bt->dl.uuid;
}

static void link_end(enum bt_link_end why)
{
    if (!bt->dl.ended) {
        bt->dl.ended = true;
        bt->dl.end = why;
    }
    hci_disconnect();
}

/* A connection to or from another player is being made */
void link_start(void)
{
    struct bt_data_link *d = &bt->dl;
    d->mine = true;
    d->ended = false;
    d->state = BT_LINK_CALLING;
    bt_timer(T_LINK, SETUP_WAIT);
}

/* The ACL link is encrypted: the caller opens the channel */
void link_secured(void)
{
    struct bt_data_link *d = &bt->dl;
    if ((bt->link.flags & LF_OUTGOING) && !d->chan &&
        !(d->chan = l2cap_open(d->psm)))
        link_end(BT_LINK_END_NO_ANSWER);
}

bool link_accept(uint16_t psm)
{
    return bt->dl.cb && bt->dl.mine && !bt->dl.chan && psm == bt->dl.psm;
}

static void say_hello(void)
{
    uint8_t *p = bt->tx + BT_HDR;
    size_t n = strlen(bt->dl.name);
    p[0] = HELLO_VERSION;
    memcpy(p + 1, bt->dl.name, n);
    l2cap_send(bt->dl.chan, 1 + n);
}

static void hello(const uint8_t *p, size_t len)
{
    struct bt_data_link *d = &bt->dl;
    struct bt_link_peer peer;
    if (!len || p[0] != HELLO_VERSION) {
        link_end(BT_LINK_END_NO_ANSWER);
        return;
    }
    memset(&peer, 0, sizeof peer);
    peer.addr = bt->link.addr;
    memcpy(peer.name, p + 1, MIN(len - 1, sizeof peer.name - 1));
    bt_timer(T_LINK, 0);
    d->calling = false;
    d->sent = d->they_read = d->read = d->told_read = 0;
    d->state = BT_LINK_UP;
    d->cb->up(&peer, bt->link.flags & LF_OUTGOING);
}

void link_event(struct l2cap_chan *c, int ev, const uint8_t *p, size_t len)
{
    struct bt_data_link *d = &bt->dl;
    switch (ev) {
    case CHAN_OPEN:
        d->chan = c;
        say_hello();
        break;
    case CHAN_DATA:
        if (!d->cb)
            break;
        if (d->state != BT_LINK_UP) {
            hello(p, len);
        } else if (len > LINK_HDR + BT_LINK_MESSAGE_MAX) {
            link_end(BT_LINK_END_LOST);     /* no player sends that */
        } else if (len >= LINK_HDR) {
            d->they_read = get_le32(p);
            if (len > LINK_HDR) {
                d->read += LINK_COST(len - LINK_HDR);
                d->cb->receive(p + LINK_HDR, len - LINK_HDR);
            }
            link_pump();
        }
        break;
    case CHAN_CLOSED:
        if (d->chan == c)
            d->chan = NULL;
        if (bt->link.state == LINK_UP)
            link_end(d->state == BT_LINK_UP ? BT_LINK_END_PEER
                                            : BT_LINK_END_NO_ANSWER);
        break;
    }
}

/* Hand messages to the controller while it has room. With none, the next
 * credit asks again (hci_rx_flow()); with too much unread, the next message
 * from the other side does. */
void link_pump(void)
{
    struct bt_data_link *d = &bt->dl;
    d->posted = false;
    while (d->cb && d->state == BT_LINK_UP && d->chan) {
        d->waiting = true;
        if (bt_link_in_flight() >= LINK_WINDOW || !bt->acl_credits)
            return;
        d->waiting = false;
        uint8_t *p = bt->tx + BT_HDR;
        size_t n = 0;
        if (d->sent - d->they_read + LINK_COST(BT_LINK_MESSAGE_MAX) <= LINK_UNREAD)
            n = d->cb->next(p + LINK_HDR, MIN(d->chan->rmtu - LINK_HDR,
                                              BT_LINK_MESSAGE_MAX));
        if (n)
            d->sent += LINK_COST(n);
        else if (d->read - d->told_read < LINK_UNREAD / 2)
            return;
        put_le32(p, d->told_read = d->read);
        l2cap_send(d->chan, LINK_HDR + n);
    }
    d->waiting = false;
}

/* The remote closed the ACL link, or it was lost */
void link_closed_by(bool lost)
{
    if (!bt->dl.ended) {
        bt->dl.ended = true;
        bt->dl.end = lost ? BT_LINK_END_LOST : BT_LINK_END_PEER;
    }
}

/* The ACL link is gone, or was not made. Only now, so that the next call
 * can start from down(). */
void link_gone(void)
{
    struct bt_data_link *d = &bt->dl;
    bool up = d->state == BT_LINK_UP, tell = up || d->calling;
    enum bt_link_end why = d->ended ? d->end : BT_LINK_END_LOST;
    if (!up && why != BT_LINK_END_LOCAL)
        why = BT_LINK_END_NO_ANSWER;
    bt_timer(T_LINK, 0);
    d->mine = d->ended = d->calling = d->waiting = false;
    d->chan = NULL;
    d->state = d->cb ? BT_LINK_OPEN : BT_LINK_CLOSED;
    if (d->cb && tell)
        d->cb->down(why);
}

/* T_LINK: no channel or no hello in time */
void link_timer(void)
{
    link_end(BT_LINK_END_NO_ANSWER);
}

void link_message(long id)
{
    struct bt_data_link *d = &bt->dl;
    switch (id) {
    case BT_MSG_LINK_OPEN:
        bt_timer(T_REPAGE, 0);      /* no headset now */
        hci_announce();
        break;
    case BT_MSG_LINK_CALL:
        if (!d->calling)
            break;
        if (bt->link.state == LINK_NONE)
            hci_connect(&bt->connect_addr);
        /* else a call from another player came first: that one counts */
        break;
    case BT_MSG_LINK_HANG_UP:
        if (bt->link.state != LINK_NONE)
            link_end(BT_LINK_END_LOCAL);
        break;
    case BT_MSG_LINK_CLOSE:         /* bt.c waits for the link to go */
        d->cb = NULL;
        d->calling = false;
        if (bt->up) {
            if (bt->scan != SCAN_IDLE)
                hci_scan(false);
            if (d->mine)
                link_end(BT_LINK_END_LOCAL);
            hci_announce();
        }
        break;
    case BT_MSG_LINK_KICK:
        link_pump();
        break;
    }
}

/* Any thread */

bool bt_link_open(const char *service, const char *name,
                  const struct bt_link_callbacks *cb)
{
    if (!bt || !bt->up || bt->dl.cb || bt->link.state != LINK_NONE)
        return false;
    struct bt_data_link *d = &bt->dl;
    uint32_t crc = crc_32(service, strlen(service), 0xffffffff);
    memset(d, 0, sizeof *d);
    memcpy(d->uuid, uuid_base, sizeof d->uuid);
    put_le32(d->uuid, crc);
    /* dynamic PSMs: from 0x1001, bit 0 set, bit 8 clear */
    d->psm = 0x1001 | (crc & 0x7f) << 1 | (crc >> 7 & 0x07) << 9;
    strlcpy(d->name, name, sizeof d->name);
    semaphore_init(&d->closed, 1, 0);
    bt->nfound = 0;
    d->state = BT_LINK_OPEN;
    d->cb = cb;
    queue_post(&bt->queue, BT_MSG_LINK_OPEN, 0);
    return true;
}

void bt_link_close(void)
{
    if (!bt || !bt->dl.cb)
        return;
    queue_post(&bt->queue, BT_MSG_LINK_CLOSE, 0);
    semaphore_wait(&bt->dl.closed, CLOSE_WAIT);
}

bool bt_link_search(bool start)
{
    return bt && bt->dl.cb && (!start || bt->dl.state == BT_LINK_OPEN) &&
           bt_scan(start);
}

bool bt_link_searching(void)
{
    return bt && bt->dl.cb && bt_scanning();
}

int bt_link_found(struct bt_link_peer *peers, int max)
{
    int n = 0;
    for (; bt && bt->dl.cb && n < bt->nfound && n < max; n++) {
        peers[n].addr = bt->found[n].dev.addr;
        peers[n].rssi = bt->found[n].rssi;
        strcpy(peers[n].name, bt->found[n].dev.name);
    }
    return n;
}

bool bt_link_connect(const bt_addr_t *addr)
{
    if (!bt || !bt->up || !bt->dl.cb || bt->dl.state != BT_LINK_OPEN)
        return false;
    bt->connect_addr = *addr;
    bt->dl.calling = true;
    bt->dl.state = BT_LINK_CALLING;
    queue_post(&bt->queue, BT_MSG_LINK_CALL, 0);
    return true;
}

void bt_link_disconnect(void)
{
    if (bt && bt->dl.cb)
        queue_post(&bt->queue, BT_MSG_LINK_HANG_UP, 0);
}

enum bt_link_state bt_link_state(void)
{
    return bt ? bt->dl.state : BT_LINK_CLOSED;
}

void bt_link_kick(void)
{
    if (!bt || !bt->dl.cb || bt->dl.posted)
        return;
    bt->dl.posted = true;
    queue_post(&bt->queue, BT_MSG_LINK_KICK, 0);
}

int bt_link_in_flight(void)
{
    return bt ? bt->acl_total - bt->acl_credits : 0;
}
