/* SPDX-License-Identifier: GPL-2.0-or-later */
/* L2CAP Enhanced Retransmission Mode (Core spec Vol 3, Part A, 8): one
 * channel, for obex.c or push.c. Every frame carries a number and a
 * checksum. A frame that arrives damaged is dropped as if it never came; the
 * number of the next one shows the hole, and the sender sends again from
 * there (REJ). If nothing follows it, the sender polls after RETRANS_TIME
 * and learns from the answer what is missing.
 *
 * With obex.c we receive a lot and send little: its answers, one at a time
 * and a few bytes each, are the only frames of ours that carry data, so the
 * last one is all that is kept to be sent again. push.c's packets go out in
 * as many frames as they take, from the packet itself, which stays where it
 * is until all are acknowledged; the first one missing and all after it go
 * out again (or just that one, if the remote asks for it: SREJ).
 *
 * Frames that obex.c has no room for are not taken either: the remote hears
 * that we are busy (RNR) and sends them again once there is room. */
#include "bt.h"
#include <string.h>

/* Control field. I-frame (data): TxSeq in bits 1-6; S-frame (supervisory):
 * bit 0 set, its function, P. Both: F, ReqSeq (the frame expected next). */
#define CTRL_S          0x0001
#define CTRL_TXSEQ(n)   ((n) << 1)
#define CTRL_FUNC       0x000c
#define CTRL_RR         0x0000  /* receiver ready */
#define CTRL_REJ        0x0004  /* send again from ReqSeq on */
#define CTRL_RNR        0x0008  /* receiver not ready */
#define CTRL_SREJ       0x000c  /* send ReqSeq again */
#define CTRL_P          0x0010  /* poll: answer with F */
#define CTRL_F          0x0080
#define CTRL_REQSEQ(n)  ((n) << 8)
#define CTRL_SAR        0xc000  /* segmentation: */
#define CTRL_SAR_START  0x4000  /* ...an SDU's first part, its length first */
#define CTRL_SAR_END    0x8000
#define CTRL_SAR_MIDDLE 0xc000
#define CTRL_LEN        2
#define SDU_LEN         2
#define FCS_LEN         2
#define SEQ_MASK        0x3f

#define POLLS           10      /* unanswered, then the channel is closed */

#ifndef HAVE_BT_FILES
#define obex_accept()       false
#define obex_open(checked)  ((void)0)
#define obex_rx(p, len)     ((void)0)
#define obex_takes(len)     true
#define obex_writable()     ((void)0)
#define obex_closed()       ((void)0)
#endif

/* CRC-16 (x^16 + x^15 + x^2 + 1, reflected) of every byte that comes: in RAM
 * and without a table, as some players' flash has no cache */
static NO_INLINE uint16_t ICODE_ATTR crc16(const uint8_t *p, size_t n)
{
    unsigned crc = 0;
    while (n--) {
        unsigned x = (crc ^ *p++) & 0xff;
        crc = crc >> 8 ^ x << 6 ^ x << 7;
        x ^= x >> 4;
        x ^= x >> 2;
        x ^= x >> 1;
        if (x & 1)              /* an odd number of bits */
            crc ^= 0xc001;
    }
    return crc;
}

/* A frame with the len bytes of information at buf + BT_HDR + CTRL_LEN;
 * every frame acknowledges what came. The checksum covers the L2CAP header,
 * which acl_send() writes again. */
static void frame_send(uint8_t *buf, uint16_t ctrl, size_t len)
{
    struct ertm *e = &bt->ertm;
    uint8_t *p = buf + BT_HDR, *h = p - L2CAP_HDR;
    len += CTRL_LEN;
    put_le16(h, len + FCS_LEN);
    put_le16(h + 2, e->c->rcid);
    put_le16(p, ctrl | CTRL_REQSEQ(e->rx_seq));
    put_le16(p + len, crc16(h, L2CAP_HDR + len));
    e->rx_acked = e->rx_seq;
    acl_send(buf, e->c->rcid, len + FCS_LEN, false);
}

static void s_send(uint16_t func)
{
    frame_send(bt->tx, CTRL_S | func, 0);
}

/* Ask what the remote has, until it answers (F): our frame was not
 * acknowledged, or it has to know that we are no longer busy */
static void poll(void)
{
    s_send((bt->ertm.busy ? CTRL_RNR : CTRL_RR) | CTRL_P);
    bt->ertm.polls++;
    bt_timer(T_ERTM, ERTM_RETRANS_TIME * HZ / 1000);
}

/* The frame expected next did not come, or found no room */
static void send_again(void)
{
    bt->ertm.rejected = true;
    bt->ertm.missed = false;
    bt->ertm.resent++;
    s_send(CTRL_REJ);
}

/* Our answer, for the first time or again */
static void answer_send(uint16_t final)
{
    struct ertm *e = &bt->ertm;
    memcpy(bt->tx + BT_HDR + CTRL_LEN, e->answer, e->answer_len);
    frame_send(bt->tx, CTRL_TXSEQ(e->tx_seq) | final, e->answer_len);
    bt_timer(T_ERTM, ERTM_RETRANS_TIME * HZ / 1000);
}

bool ertm_send(const uint8_t *p, size_t len)
{
    struct ertm *e = &bt->ertm;
    if (!e->c || e->answer_len || e->remote_busy || len > sizeof e->answer)
        return false;
    memcpy(e->answer, p, len);
    e->answer_len = len;
    answer_send(0);
    return true;
}

#ifdef HAVE_BT_SEND
#if BT_HDR + 4 > RFCOMM_HEADROOM
#error RFCOMM_HEADROOM
#endif
static unsigned unacked(void)
{
    return push_mine() ? bt->ertm.tx_out : bt->ertm.answer_len != 0;
}

/* The remote is busy, and push.c has more for it */
static bool packet_waits(void)
{
    return push_mine() && bt->ertm.remote_busy && bt->ertm.tx;
}

/* The packet's frame n after the first unacknowledged one. Its headers and
 * checksum go over the bytes around it, which are put back. */
static void part_send(unsigned n)
{
    struct ertm *e = &bt->ertm;
    size_t at = e->tx_at + n * e->tx_part;
    size_t len = MIN(e->tx_part, e->tx_len - at), hdr = CTRL_LEN;
    uint16_t sar = 0;
    if (len < e->tx_len)
        sar = !at ? CTRL_SAR_START :
              at + len == e->tx_len ? CTRL_SAR_END : CTRL_SAR_MIDDLE;
    if (sar == CTRL_SAR_START)
        hdr += SDU_LEN;
    uint8_t *p = e->tx + at, *buf = p - hdr - BT_HDR;
    uint8_t before[BT_HDR + CTRL_LEN + SDU_LEN], after[FCS_LEN];
    memcpy(before, buf, BT_HDR + hdr);
    memcpy(after, p + len, FCS_LEN);
    if (sar == CTRL_SAR_START)
        put_le16(p - SDU_LEN, e->tx_len);
    frame_send(buf, CTRL_TXSEQ((e->tx_seq + n) & SEQ_MASK) | sar,
               hdr - CTRL_LEN + len);
    memcpy(buf, before, BT_HDR + hdr);
    memcpy(p + len, after, FCS_LEN);
    bt_timer(T_ERTM, ERTM_RETRANS_TIME * HZ / 1000);
}

/* push.c's packet, new or on its way: the frames the remote and the
 * controller have room for now. Returns the bytes acknowledged; the packet
 * must stay until all are. */
size_t ertm_packet(uint8_t *p, size_t len)
{
    struct ertm *e = &bt->ertm;
    uint8_t window = MIN(MAX(e->tx_limits[1], 1), SEQ_MASK);
    uint8_t transmissions = e->tx_limits[2];    /* 0: no limit */
    if (!e->tx) {
        e->tx = p;
        e->tx_len = len;
        e->tx_at = 0;
    }
    while (!e->remote_busy && !e->polls) {
        if (e->tx_next == e->tx_out &&
            (e->tx_out == window ||
             e->tx_at + e->tx_out * e->tx_part >= e->tx_len))
            break;
        bt->push.waiting = true;
        if (!bt->acl_credits)
            break;
        bt->push.waiting = false;
        if (e->tx_next < e->tx_out) {
            if (!e->tx_next && transmissions &&
                ++e->tx_tries == transmissions) {
                logf("bt: ertm: %u transmissions", transmissions);
                l2cap_close(e->c);
                return 0;
            }
            e->resent++;
        }
        part_send(e->tx_next);
        if (e->tx_next++ == e->tx_out)
            e->tx_out++;
    }
    if (e->remote_busy && !e->polls && !bt->timers[T_ERTM])
        bt_timer(T_ERTM, ERTM_MONITOR_TIME * HZ / 1000);    /* see below */
    if (e->tx_at < e->tx_len)
        return e->tx_at;
    e->tx = NULL;
    return len;
}

/* n of its frames were acknowledged */
static void parts_acked(unsigned n)
{
    struct ertm *e = &bt->ertm;
    e->tx_at += n * e->tx_part;
    e->tx_out -= n;
    e->tx_next -= MIN(n, e->tx_next);
    e->tx_tries = 0;
}

/* What a frame (its control field) asks of push.c's: the one at n after the
 * first unacknowledged one again (one), or all of them. Never more than it
 * asks: a remote with a window over 32 may take an old frame that comes late
 * for a new one. So the answer to our poll that asks for a frame sent again
 * since the poll gets nothing. */
static void parts_again(uint16_t ctrl, bool one, unsigned n, bool all,
                        bool polled)
{
    struct ertm *e = &bt->ertm;
    uint8_t seq = one ? (ctrl >> 8 & SEQ_MASK) + 1 : 0;
    bool sent = (ctrl & CTRL_F) && seq && seq == e->tx_srej;
    if (ctrl & CTRL_F)
        e->tx_srej = 0;
    else if (seq)
        e->tx_srej = e->polls ? seq : 0;
    if (all)
        e->tx_next = 0;                 /* ertm_packet() sends them */
    if (polled)
        s_send(CTRL_RR | CTRL_F);
    if (sent && e->tx_out) {
        bt_timer(T_ERTM, ERTM_RETRANS_TIME * HZ / 1000);
    } else if (one && e->tx && n < e->tx_out) {
        e->resent++;
        part_send(n);
    }
    if (packet_waits() && !e->polls)    /* in case we miss its RR */
        bt_timer(T_ERTM, ERTM_MONITOR_TIME * HZ / 1000);
}
#else
#define unacked()           (bt->ertm.answer_len != 0)
#define packet_waits()      false
#define parts_acked(n)      ((void)0)
#define parts_again(ctrl, one, n, all, polled) ((void)0)
#endif

/* ReqSeq, P, F and the function of any frame that came whole */
static void control_rx(uint16_t ctrl)
{
    struct ertm *e = &bt->ertm;
    unsigned func = ctrl & CTRL_S ? ctrl & CTRL_FUNC : CTRL_RR;
    bool polled = (ctrl & CTRL_S) && (ctrl & CTRL_P), again = false;
    bool one = push_mine() && func == CTRL_SREJ;
    unsigned acked = ((ctrl >> 8) - e->tx_seq) & SEQ_MASK, out = unacked();

    if (acked && acked <= out && !(one && !polled)) {
        e->tx_seq = (e->tx_seq + acked) & SEQ_MASK;
        e->answer_len = 0;
        parts_acked(acked);
        if (acked == out && !e->polls)
            bt_timer(T_ERTM, 0);
    }
    if (ctrl & CTRL_S) {
        bool busy = func == CTRL_RNR;
        again = func == CTRL_REJ || (func == CTRL_SREJ && !one) ||
                (e->remote_busy && !busy);
        e->remote_busy = busy;
    }
    if ((ctrl & CTRL_F) && e->polls) {      /* the answer to our poll */
        e->polls = 0;
        bt_timer(T_ERTM, 0);
        again = !one;
    }
    if (push_mine())
        parts_again(ctrl, one, polled ? 0 : acked, again, polled);
    else if (again && e->answer_len && !e->remote_busy)
        answer_send(polled ? CTRL_F : 0);
    else if (polled)
        s_send((e->busy ? CTRL_RNR : CTRL_RR) | CTRL_F);
}

/* A PDU for the channel, with its L2CAP header */
void ertm_rx(const uint8_t *pdu, size_t len)
{
    struct ertm *e = &bt->ertm;
    if (len < L2CAP_HDR + CTRL_LEN + FCS_LEN)
        return;
    len -= FCS_LEN;
    if (crc16(pdu, len) != get_le16(pdu + len)) {
        e->damaged++;
        return;
    }
    uint16_t ctrl = get_le16(pdu + L2CAP_HDR);
    const uint8_t *p = pdu + L2CAP_HDR + CTRL_LEN;
    len -= L2CAP_HDR + CTRL_LEN;
    control_rx(ctrl);
    if (ctrl & CTRL_S) {
        if (!push_mine() && !e->answer_len && !e->remote_busy)
            obex_writable();            /* it waited while it was busy */
        return;
    }

    unsigned ahead = ((ctrl >> 1) - e->rx_seq) & SEQ_MASK;
    if (ahead >= ERTM_WINDOW)
        return;                         /* one we have */
    if (ahead) {
        if (!e->rejected && !e->missed)
            send_again();
        return;
    }
    if (!push_mine() && !obex_takes(len)) {
        e->missed = true;               /* ertm_run() asks for it again */
        return;
    }
    e->rx_seq = (e->rx_seq + 1) & SEQ_MASK;
    e->rejected = e->missed = false;
    if ((ctrl & CTRL_SAR) == CTRL_SAR_START) {
        if (len < SDU_LEN)
            return;
        p += SDU_LEN;
        len -= SDU_LEN;
    }
    if (push_mine()) {
        push_rx(p, len);
        return;
    }
    obex_rx(p, len);
    if (e->c && !e->answer_len)
        obex_writable();
}

/* The thread's top level, after obex_run() made room */
void ertm_run(void)
{
    struct ertm *e = &bt->ertm;
    if (!e->c)
        return;
    bool busy = !push_mine() && !obex_takes(ERTM_MPS);
    if (busy != e->busy) {
        e->busy = busy;
        if (busy)
            s_send(CTRL_RNR);
        else
            poll();
    } else if (e->missed && !busy && !e->polls) {
        send_again();
    } else if (((e->rx_seq - e->rx_acked) & SEQ_MASK) >= e->ack_after) {
        s_send(busy ? CTRL_RNR : CTRL_RR);
    }
}

/* T_ERTM: our poll or our data went unanswered */
void ertm_timer(void)
{
    struct ertm *e = &bt->ertm;
    if (!e->c || (!unacked() && !e->polls && !packet_waits()))
        return;
    if (push_mine() && !bt->acl_credits) {  /* it is not even out yet */
        bt_timer(T_ERTM, ERTM_RETRANS_TIME * HZ / 1000);
        return;
    }
    if (e->polls >= POLLS) {
        logf("bt: ertm: polls unanswered");
        l2cap_close(e->c);
        return;
    }
    poll();
}

/* The frames the remote sends at most without an acknowledgement, from its
 * configuration, before the channel opens */
void ertm_window(uint8_t frames)
{
    bt->ertm.window = MIN(frames, ERTM_WINDOW);
}

/* L2CAP events but for data, which comes to ertm_rx() */
void ertm_event(struct l2cap_chan *c, int ev)
{
    struct ertm *e = &bt->ertm;
    if (ev == CHAN_OPEN) {
        /* another opened meanwhile? */
        if (e->c || !(push_mine() || obex_accept())) {
            l2cap_close(c);
            return;
        }
        uint8_t window = e->window ? e->window : ERTM_WINDOW;
        memset(e, 0, offsetof(struct ertm, window));
        e->window = 0;
        e->ack_after = (window + 3) / 4;
#ifdef HAVE_BT_SEND
        /* each frame in one HCI packet; the first has the SDU's length */
        size_t part = MIN(get_le16(e->tx_limits + 7), bt->acl_mtu -
                          L2CAP_HDR - CTRL_LEN - FCS_LEN);
        if (push_mine() && part <= SDU_LEN) {
            l2cap_close(c);
            return;
        }
        e->tx_part = part - SDU_LEN;
#endif
        e->c = c;
        if (push_mine())
            push_open();
        else
            obex_open(true);
    } else if (ev == CHAN_CLOSED && (c == e->c || push_mine())) {
        e->c = NULL;
        bt_timer(T_ERTM, 0);
        if (push_mine())
            push_closed();
        else
            obex_closed();
    }
}
