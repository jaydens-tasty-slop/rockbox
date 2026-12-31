/* SPDX-License-Identifier: GPL-2.0-or-later */
/* HID device (Bluetooth HID Profile 1.1): the player as a keyboard, media
 * remote and mouse (bt_remote.h). The host reads the HID record (sdp.c) with
 * remote_descriptor.h, pairs, and opens the control and interrupt
 * channels; or we call a host paired before and open them.
 *
 * bt->remote.open is set while it is open; bt->remote.mine while the ACL
 * link belongs to it. */
#include "config.h"
#include <string.h>
#include "system.h"
#include "string-extra.h"
#include "bt.h"

/* HIDP transaction header: type << 4 | parameter */
#define HIDP_TYPE_MASK      0xf0
#define HIDP_PARAM_MASK     0x0f
#define HIDP_HANDSHAKE      0x00
#define HIDP_CONTROL        0x10
#define HIDP_GET_REPORT     0x40
#define HIDP_SET_REPORT     0x50
#define HIDP_GET_PROTOCOL   0x60
#define HIDP_SET_PROTOCOL   0x70
#define HIDP_SET_IDLE       0x90
#define HIDP_DATA           0xa0
#define HANDSHAKE_OK        0x00
#define HANDSHAKE_UNSUPPORTED 0x03
#define CONTROL_UNPLUG      0x05
#define REPORT_INPUT        0x01

#define KEYS_LEN            8       /* the boot keyboard's report */

#define SETUP_WAIT          (30 * HZ)   /* the host's user may have to agree */
#define CLOSE_WAIT          (5 * HZ)

static bool channels_open(void)
{
    struct bt_remote *r = &bt->remote;
    return r->ctrl && r->intr && r->ctrl->state == CH_OPEN &&
           r->intr->state == CH_OPEN;
}

/* Thread */

/* A connection to or from a host is being made */
void remote_start(void)
{
    struct bt_remote *r = &bt->remote;
    r->mine = true;
    r->boot = false;
    r->state = BT_REMOTE_CONNECTING;
    r->tail = r->head;
    bt_timer(T_REMOTE, SETUP_WAIT);
}

/* The ACL link is encrypted: whoever paged opens the channels */
void remote_secured(void)
{
    if ((bt->link.flags & LF_OUTGOING) && !bt->remote.ctrl)
        bt->remote.ctrl = l2cap_open(PSM_HID_CTRL);
}

bool remote_accept(uint16_t psm)
{
    return psm == PSM_HID_CTRL ? !bt->remote.ctrl :
           psm == PSM_HID_INTR && !bt->remote.intr;
}

static void answer(uint8_t header, int parameter)
{
    uint8_t *p = bt->tx + BT_HDR;
    p[0] = header;
    if (parameter >= 0)
        p[1] = parameter;
    l2cap_send(bt->remote.ctrl, parameter >= 0 ? 2 : 1);
}

/* The host's requests on the control channel */
static void control(const uint8_t *p, size_t len)
{
    struct bt_remote *r = &bt->remote;
    if (!len)
        return;
    switch (p[0] & HIDP_TYPE_MASK) {
    case HIDP_CONTROL:
        if ((p[0] & HIDP_PARAM_MASK) == CONTROL_UNPLUG) {
            bt_key_forget(&bt->link.addr);
            hci_disconnect();
        }
        break;
    case HIDP_SET_PROTOCOL:
        r->boot = !(p[0] & 1);
        /* fall through */
    case HIDP_SET_REPORT:           /* the keyboard's lights: we have none */
    case HIDP_SET_IDLE:
        answer(HIDP_HANDSHAKE | HANDSHAKE_OK, -1);
        break;
    case HIDP_GET_PROTOCOL:
        answer(HIDP_DATA, !r->boot);
        break;
    default:
        answer(HIDP_HANDSHAKE | HANDSHAKE_UNSUPPORTED, -1);
        break;
    }
}

void remote_event(struct l2cap_chan *c, int ev, const uint8_t *p, size_t len)
{
    struct bt_remote *r = &bt->remote;
    struct l2cap_chan **slot = c->psm == PSM_HID_CTRL ? &r->ctrl : &r->intr;
    switch (ev) {
    case CHAN_OPEN:
        *slot = c;
        if (slot == &r->ctrl && (bt->link.flags & LF_OUTGOING) && !r->intr)
            r->intr = l2cap_open(PSM_HID_INTR);
        if (channels_open()) {
            bt_timer(T_REMOTE, 0);
            bt_key_used(&bt->link.addr);
            r->state = BT_REMOTE_UP;
        }
        break;
    case CHAN_DATA:
        if (c == r->ctrl)
            control(p, len);
        break;
    case CHAN_CLOSED:
        if (*slot == c) {
            *slot = NULL;
            if (bt->link.state == LINK_UP)
                hci_disconnect();
        }
        break;
    }
}

/* Hand reports to the controller while it has room; with none, the next
 * credit asks again (hci_rx_flow()) */
void remote_pump(void)
{
    struct bt_remote *r = &bt->remote;
    while (r->state == BT_REMOTE_UP && channels_open()) {
        struct bt_remote_report q;
        r->waiting = true;
        if (bt->acl_credits < bt->acl_total)
            return;             /* one at a time: mouse moves add up */
        r->waiting = false;
        int irq = disable_irq_save();
        bool any = r->tail != r->head;
        if (any)
            q = r->ring[r->tail++ % REMOTE_RING];
        restore_irq(irq);
        if (!any)
            return;
        if (r->boot && q.id != REPORT_KEYS)
            continue;           /* not in the boot protocol */
        uint8_t *p = bt->tx + BT_HDR;
        p[0] = HIDP_DATA | REPORT_INPUT;
        p[1] = q.id;
        memset(p + 2, 0, KEYS_LEN);
        if (q.id == REPORT_KEYS) {
            p[2] = q.data[0];
            p[4] = q.data[1];
        } else {
            memcpy(p + 2, q.data, sizeof q.data);
        }
        l2cap_send(r->intr, 2 + (q.id == REPORT_KEYS ? KEYS_LEN :
                                 q.id == REPORT_MEDIA ? 2 : 4));
    }
    r->waiting = false;
}

/* The ACL link is gone, or was not made */
void remote_gone(void)
{
    struct bt_remote *r = &bt->remote;
    bt_timer(T_REMOTE, 0);
    r->mine = r->waiting = false;
    r->ctrl = r->intr = NULL;
    r->state = r->open ? BT_REMOTE_OPEN : BT_REMOTE_CLOSED;
}

/* T_REMOTE: the channels did not come up */
void remote_timer(void)
{
    hci_disconnect();
}

void remote_message(long id)
{
    struct bt_remote *r = &bt->remote;
    switch (id) {
    case BT_MSG_REMOTE_OPEN:
        bt_timer(T_REPAGE, 0);      /* no headset now */
        hci_announce();
        break;
    case BT_MSG_REMOTE_CALL:
        if (bt->link.state == LINK_NONE && r->open)
            hci_connect(&bt->connect_addr);
        break;
    case BT_MSG_REMOTE_CLOSE:       /* bt.c waits for the link to go */
        r->open = false;
        if (bt->up) {
            if (r->mine)
                hci_disconnect();
            else
                r->state = BT_REMOTE_CLOSED;
            hci_announce();
        }
        break;
    case BT_MSG_REMOTE_KICK:
        remote_pump();
        break;
    }
}

/* Any thread */

bool bt_remote_open(const char *name)
{
    if (!bt || !bt->up || bt->remote.open || bt->link.state != LINK_NONE ||
        link_open())
        return false;
    struct bt_remote *r = &bt->remote;
    memset(r, 0, sizeof *r);
    strlcpy(r->name, name, sizeof r->name);
    semaphore_init(&r->closed, 1, 0);
    r->state = BT_REMOTE_OPEN;
    r->open = true;
    queue_post(&bt->queue, BT_MSG_REMOTE_OPEN, 0);
    return true;
}

void bt_remote_close(void)
{
    if (!bt || !bt->remote.open)
        return;
    queue_post(&bt->queue, BT_MSG_REMOTE_CLOSE, 0);
    semaphore_wait(&bt->remote.closed, CLOSE_WAIT);
}

enum bt_remote_state bt_remote_state(void)
{
    return bt ? bt->remote.state : BT_REMOTE_CLOSED;
}

bool bt_remote_connect(const bt_addr_t *addr)
{
    if (bt_remote_state() != BT_REMOTE_OPEN)
        return false;
    bt->connect_addr = *addr;
    queue_post(&bt->queue, BT_MSG_REMOTE_CALL, 0);
    return true;
}

/* Add a mouse report's movement to one that waits; false if that holds
 * other buttons or has no room for it */
static bool add_movement(struct bt_remote_report *q, const uint8_t data[4])
{
    int sum[4];
    if (q->id != REPORT_MOUSE || q->data[0] != data[0])
        return false;
    for (int i = 1; i < 4; i++) {
        sum[i] = (int8_t)q->data[i] + (int8_t)data[i];
        if (sum[i] < -127 || sum[i] > 127)
            return false;
    }
    for (int i = 1; i < 4; i++)
        q->data[i] = sum[i];
    return true;
}

/* Queue a report; a mouse one goes into the last that waits, if it can */
static bool report(uint8_t id, const uint8_t data[4])
{
    if (bt_remote_state() != BT_REMOTE_UP)
        return false;
    struct bt_remote *r = &bt->remote;
    bool ok = true;
    int irq = disable_irq_save();
    struct bt_remote_report *last = &r->ring[(uint8_t)(r->head - 1) % REMOTE_RING];
    if (id == REPORT_MOUSE && r->head != r->tail && add_movement(last, data)) {
        /* nothing more to queue */
    } else if ((uint8_t)(r->head - r->tail) < REMOTE_RING) {
        struct bt_remote_report *q = &r->ring[r->head % REMOTE_RING];
        q->id = id;
        memcpy(q->data, data, sizeof q->data);
        r->head++;
    } else {
        ok = false;
    }
    restore_irq(irq);
    queue_post(&bt->queue, BT_MSG_REMOTE_KICK, 0);
    return ok;
}

bool bt_remote_key(uint8_t mods, uint8_t key)
{
    return report(REPORT_KEYS, (uint8_t[4]){ mods, key });
}

bool bt_remote_media(uint16_t usage)
{
    return report(REPORT_MEDIA, (uint8_t[4]){ usage & 0xff, usage >> 8 });
}

bool bt_remote_mouse(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel)
{
    return report(REPORT_MOUSE, (uint8_t[4]){ buttons, dx, dy, wheel });
}
