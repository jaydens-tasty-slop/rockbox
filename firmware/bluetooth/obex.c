/* SPDX-License-Identifier: GPL-2.0-or-later */
/* OBEX object push server (OBEX 1.5 subset, OPP 1.2): a computer or phone
 * connects and sends files, one Put each, several in a row. It comes on an
 * L2CAP channel of ours (ertm.c), where checksums find what the radio or an
 * adapter damages and it is sent again, or, if it does not know that one,
 * on RFCOMM (OPP_CHANNEL), where nothing does: the apps say so. Requests are read as they
 * arrive, so a packet may be as long as OBEX allows (MAX_PACKET): of a
 * request only its header, Connect's fields and the headers we use (Name,
 * Length, Target) are kept, and a body goes to the stage, then the file.
 *
 * A Put's first packet offers the file once its Name and Length are in
 * (at its body, or at its end): the client gets no more credits, or hears
 * that we are busy (obex_takes()), the bytes of the frame after that point
 * wait at the stage's end, and the offer goes to the apps
 * (SYS_BT_FILE_OFFER, bt_file_accept() or
 * bt_file_reject()). Accepted, the body is staged and written in chunks;
 * refused, cancelled or not written, the rest of the packet is read and
 * dropped (OBEX_DROP), and the answer goes out at its end. RFCOMM credits
 * reach no further than the end of the packet being read, but for a
 * file's Continue, which carries those of its next packet, as far as the
 * file's length goes (obex_credits()). Between requests the client holds
 * one, what the ring at rest takes, unless it broke a file off holding
 * more.
 *
 * An accepted file takes a transfer buffer from the memory playback gave
 * up (the apps stop it first): the receive ring moves there, so that the
 * sender can have XFER_WINDOW frames on the way, and the stage grows so
 * that the file is written XFER_CHUNK at a time. It is given back once
 * the file has ended and the sender holds no more credits than the ring
 * at rest takes, or when the connection goes; until then the next offer's
 * frames wait in its stage. Without the memory, the file comes through buf
 * and the ring at rest.
 *
 * Answers and file writes happen in obex_run(), from the thread's top
 * level: the receive path is deep in the thread's small stack. A file
 * that does not arrive whole (refused on the way, cancelled, aborted, cut
 * off, not written) is deleted. */
#include "bt.h"
#include "obex.h"
#include <errno.h>
#include <string.h>
#include "button.h"
#include "core_alloc.h"
#include "file.h"
#include "rbunicode.h"
#include "string-extra.h"
#include "system.h"

/* buf, per connection: the Name header as sent (UTF-16), the file name
 * made of it, the path it goes to, and the stage at rest: body bytes
 * waiting to be written, or while an offer waits, the bytes that came
 * after its headers (a frame at most, more in a lent stage) */
#define NAME_RAW        512     /* 255 characters and the NUL */
#define NAME_AT         NAME_RAW
#define PATH_AT         (NAME_AT + BT_FILE_NAME_MAX)
#define STAGE_AT        (PATH_AT + MAX_PATH)
#define STAGE_SIZE      2048
#define HELD_MAX        BT_MTU
#define BUF_SIZE        (STAGE_AT + STAGE_SIZE)
#define WRITE_CHUNK     1024    /* written once this much is staged */

/* The transfer buffer, at most: the ring for XFER_WINDOW frames, the
 * stage for a chunk and the frames on their way meanwhile. With less (but
 * XFER_MIN) the ring takes a third of it and a chunk half of the rest. */
#define XFER_WINDOW     32
#define XFER_CHUNK      32768
#define XFER_MIN        8192
#define XFER_ALIGN      32      /* the stage's start: DMA, cache lines */
#define SECTOR          512     /* chunks keep the file's writes aligned */

#define EXT_MAX         16      /* a name cut short keeps an extension up to
                                 * this long (UTF-8 bytes, with its dot) */
#define REPOST          (2 * HZ)    /* an offer goes to the apps again */
#define SILENCE         (45 * HZ)   /* a file, and nothing comes: give up */
#define REST_CREDITS    1       /* between requests: the frames the ring at
                                 * rest takes */

/* The object (file) a Put sends: none; offered, waiting for the apps;
 * being written; ended (refused, cancelled, failed), the rest of the
 * packet being dropped, o->stop its answer */
enum { OBEX_IDLE, OBEX_OFFER, OBEX_RECEIVE, OBEX_DROP };
/* The apps' answer to an offer */
enum { ANSWER_NONE, ANSWER_ACCEPT, ANSWER_REJECT };
/* Reading a header: its identifier, the two bytes of its length, its
 * value */
enum { HS_ID, HS_LEN0, HS_LEN1, HS_VALUE };

static char *name_buf(struct obex *o)
{
    return (char *)o->buf + NAME_AT;
}

static char *path_buf(struct obex *o)
{
    return (char *)o->buf + PATH_AT;
}

static uint8_t op(const struct obex *o)
{
    return o->pkt[0];
}

static bool is_put(const struct obex *o)
{
    return (op(o) & ~OP_FINAL) == OP_PUT;
}

static void disconnect(struct obex *o)
{
    l2cap_close(o->checked ? bt->ertm.c : bt->rfcomm.l2);
}

/* Send o->resp, or it waits for obex_writable() */
static void send_resp(struct obex *o, size_t len)
{
    bool sent = !o->connected || (o->checked ? ertm_send(o->resp, len) :
                                          rfcomm_answer(o->resp, len));
    o->resp_len = sent ? 0 : len;
}

static void respond(struct obex *o, uint8_t code)
{
    o->resp[0] = code;
    put_be16(o->resp + 1, PKT_HDR);
    send_resp(o, PKT_HDR);
}

/* A response to Connect: its fields, our largest packet */
static void respond_connect(struct obex *o, uint8_t code)
{
    uint8_t *r = o->resp;
    r[0] = code;
    put_be16(r + 1, CONNECT_RSP);
    r[3] = OBEX_VERSION;
    r[4] = 0;                       /* flags */
    put_be16(r + 5, o->checked ? ERTM_MTU : MAX_PACKET);
    send_resp(o, CONNECT_RSP);
}

/* The object ends in state (BT_FILE_DONE or _FAILED): a file not whole
 * is deleted. An offered one is kept as the last to end (for the apps,
 * which may look after the next is offered). Returns its end. */
static enum bt_file_state object_end(struct obex *o,
                                     enum bt_file_state state)
{
    bt_timer(T_OBEX, 0);
    o->fill = 0;
    if (o->fd >= 0) {
        if (close(o->fd) < 0)
            state = BT_FILE_FAILED;
        o->fd = -1;
        if (state != BT_FILE_DONE)
            remove(path_buf(o));
    }
    if (o->state == OBEX_OFFER || o->state == OBEX_RECEIVE) {
        logf("bt: obex file %u %s, %lu bytes", o->id,
             state == BT_FILE_DONE ? "done" : "failed", (unsigned long)o->done);
        if (o->checked)
            logf("bt: obex %u frames damaged, %u times asked again",
                 bt->ertm.damaged, bt->ertm.resent);
        o->last_id = o->id;
        o->last_state = state;
        o->last_size = o->size;
        o->last_done = o->done;
        o->last_checked = o->checked;
    }
    o->state = OBEX_IDLE;
    return state;
}

/* End the object; the rest of the packet is dropped, then answered rsp */
static void object_stop(struct obex *o, uint8_t rsp)
{
    object_end(o, BT_FILE_FAILED);
    o->state = OBEX_DROP;
    o->stop = rsp;
    o->heard = current_tick;
    bt_timer(T_OBEX, SILENCE);
}

/* Write the stage to the file: whole chunks, or all of it. A write error
 * stops the object. */
static void flush(struct obex *o, bool all)
{
    if (o->state != OBEX_RECEIVE)
        return;
    size_t n = all ? o->fill : o->fill / o->chunk * o->chunk;
    if (!n)
        return;
    ssize_t w = write(o->fd, o->stage, n);
    if (w != (ssize_t)n) {
        logf("bt: obex file %u not written", o->id);
        object_stop(o, w >= 0 || errno == ENOSPC ? RSP_FULL : RSP_INTERNAL);
        return;
    }
    o->fill -= n;
    memmove(o->stage, o->stage + n, o->fill);
}

/* UTF-16BE characters from..to of u to UTF-8 at out, at most room bytes,
 * each one safe in a file name; returns the bytes written, *end the
 * character it stopped at */
static size_t name_encode(const uint8_t *u, size_t from, size_t to,
                          char *out, size_t room, size_t *end)
{
    size_t n = 0, i = from;
    while (i < to) {
        unsigned long c = get_be16(u + 2 * i);
        unsigned long lo = i + 1 < to ? get_be16(u + 2 * i + 2) : 0;
        size_t step = 1;
        if (c >= 0xd800 && c < 0xdc00 && lo >= 0xdc00 && lo < 0xe000) {
            c = 0x10000 + ((c - 0xd800) << 10) + (lo - 0xdc00);
            step = 2;
        } else if (c >= 0xd800 && c < 0xe000) {
            c = '_';                /* a lone surrogate */
        }
        if (c < 0x20 || c == 0x7f || (c < 0x80 && strchr("/\\:*?\"<>|", c)) ||
            (c == '.' && i == 0))   /* no ".", ".." or hidden names */
            c = '_';
        unsigned char utf8[4];
        size_t len = utf8encode(c, utf8) - utf8;
        if (len > room - n)
            break;
        memcpy(out + n, utf8, len);
        n += len;
        i += step;
    }
    *end = i;
    return n;
}

/* The Name header kept (UTF-16BE, len bytes) as a safe UTF-8 file name in
 * name_buf(); one too long loses the end of its base name, not its
 * extension, and none ends in a dot or space (FAT takes neither). False
 * if it is empty. */
static bool name_decode(struct obex *o, size_t len)
{
    const uint8_t *u = o->buf;
    char *name = name_buf(o), ext[EXT_MAX];
    size_t chars = 0, dot = 0, elen = 0, end;
    while (chars < len / 2 && get_be16(u + 2 * chars)) {
        if (get_be16(u + 2 * chars) == '.')
            dot = chars;
        chars++;
    }
    if (dot) {
        elen = name_encode(u, dot, chars, ext, sizeof ext, &end);
        if (end < chars)
            dot = elen = 0;         /* a long one: not an extension */
    }
    size_t n = name_encode(u, 0, dot ? dot : chars, name,
                           BT_FILE_NAME_MAX - 1 - elen, &end);
    memcpy(name + n, ext, elen);
    n += elen;
    while (n && (name[n - 1] == '.' || name[n - 1] == ' '))
        n--;
    name[n] = '\0';
    return n > 0;
}

/* The sender's name for the apps: its device name, else its address */
static void device_name(char *buf)
{
    const struct bt_link *l = &bt->link;
    if (!bt->obex.connected) {
        buf[0] = '\0';
    } else if (l->name[0]) {
        strlcpy(buf, l->name, BT_NAME_MAX);
    } else {
        char addr[BT_ADDR_STR];
        bt_addr_format(&l->addr, addr);
        strlcpy(buf, addr, BT_NAME_MAX);
    }
}

/* A header's value starts (o->hlen bytes): a Put's first packet keeps
 * Name and Length; at its body, with a file to offer, reading stops
 * (o->hold) until the apps answer */
static void value_start(struct obex *o)
{
    if (op(o) == OP_CONNECT && o->hi == HI_TARGET)
        o->target = true;
    if (!is_put(o))
        return;
    if (o->hi == HI_BODY || o->hi == HI_END_OF_BODY) {
        o->body = true;
        if (o->state == OBEX_IDLE && o->buf && o->hlen)
            o->hold = true;
    } else if (o->hi == HI_LENGTH && o->state == OBEX_IDLE) {
        o->size = 0;
    }
}

/* n bytes of a header's value, at offset at in it */
static void value(struct obex *o, const uint8_t *p, size_t n, size_t at)
{
    if (!is_put(o))
        return;
    switch (o->hi) {
    case HI_NAME:
        if (o->state == OBEX_IDLE && o->buf && at < NAME_RAW - 2) {
            size_t k = MIN(n, NAME_RAW - 2 - at);
            memcpy(o->buf + at, p, k);
            o->name_len = at + k;
        }
        break;
    case HI_LENGTH:
        if (o->state == OBEX_IDLE)
            while (n--)
                o->size = o->size << 8 | *p++;
        break;
    case HI_BODY:
    case HI_END_OF_BODY:
        if (o->state != OBEX_RECEIVE)
            break;
        if (n > o->stage_size - o->fill ||      /* past its credits */
            (o->size && n > o->size - o->done)) {   /* or its Length */
            object_stop(o, RSP_BAD_REQUEST);
            break;
        }
        memmove(o->stage + o->fill, p, n);     /* held bytes: from the stage */
        o->fill += n;
        o->done += n;
        break;
    }
}

/* Bytes of the request being read: its header (and Connect's fields),
 * then its headers. Stops at its end (o->ready) and at an offer's body
 * (o->hold): what is left of the frame, and of any frames a sender that
 * broke a file off had credits for, then waits in the stage. Bytes beyond
 * that, which no credit of ours let through, close the connection. */
static void parse(struct obex *o, const uint8_t *p, size_t n)
{
    while (n && !o->ready && !o->hold) {
        size_t fields = o->got >= 1 && op(o) == OP_CONNECT ?
                        PKT_HDR + CONNECT_FIELDS : PKT_HDR;
        if (o->got < fields) {
            o->pkt[o->got++] = *p++;
            n--;
            if (o->got == PKT_HDR) {
                o->len = get_be16(o->pkt + 1);
                if (o->len < fields) {
                    logf("bt: obex bad packet length");
                    disconnect(o);
                    return;
                }
                if (is_put(o) && o->state == OBEX_IDLE) {
                    o->name_len = 0;
                    o->size = 0;
                }
            }
        } else if (o->hstate == HS_VALUE) {
            size_t k = MIN(n, o->hlen);
            value(o, p, k, o->hat);
            o->hat += k;
            o->hlen -= k;
            o->got += k;
            p += k;
            n -= k;
            if (!o->hlen)
                o->hstate = HS_ID;
        } else {
            uint8_t c = *p++;
            n--;
            o->got++;
            switch (o->hstate) {
            case HS_ID:
                o->hi = c;
                o->hat = 0;
                if ((c & HI_KIND_MASK) >= HI_BYTE) {
                    o->hlen = (c & HI_KIND_MASK) == HI_BYTE ? 1 : 4;
                    o->hstate = HS_VALUE;
                    value_start(o);
                } else {
                    o->hstate = HS_LEN0;
                }
                break;
            case HS_LEN0:
                o->hlen = c << 8;
                o->hstate = HS_LEN1;
                break;
            case HS_LEN1:
                o->hlen |= c;
                if (o->hlen < HI_LEN_HDR) {
                    o->bad = true;
                    o->hlen = HI_LEN_HDR;
                }
                o->hlen -= HI_LEN_HDR;
                o->hstate = o->hlen ? HS_VALUE : HS_ID;
                value_start(o);     /* an empty body too */
                break;
            }
        }
        if (o->len && o->got >= o->len) {
            if (o->hstate != HS_ID)
                o->bad = true;      /* a header past the packet's end */
            o->ready = true;
        }
    }
    if (n && o->hold &&
        o->held + n <= (o->xfer ? o->stage_size : HELD_MAX)) {
        memmove(o->stage + o->held, p, n);
        o->held += n;
    } else if (n && o->connected) {
        logf("bt: obex %u bytes past our credits: closing", (unsigned)n);
        disconnect(o);
    }
}

/* Reading goes on after an offer's answer, with the bytes held */
static void unhold(struct obex *o)
{
    if (!o->hold)
        return;
    o->hold = false;
    size_t n = o->held;
    o->held = 0;
    parse(o, o->stage, n);
}

/* The stage in buf, and the ring at rest */
static void stage_at_rest(struct obex *o)
{
    o->stage = o->buf + STAGE_AT;
    o->stage_size = STAGE_SIZE;
    o->chunk = WRITE_CHUNK;
}

/* An accepted file's stage and ring: the transfer buffer if there is the
 * memory for it (still lent, or anew), else the stage in buf and the ring
 * at rest. An offer's held bytes move along. */
static void xfer_take(struct obex *o)
{
    if (o->xfer)
        return;
    size_t ring = (XFER_WINDOW + 2) * BT_RX_FRAME + BT_RX_EVENT_ROOM;
    size_t size = MIN(core_allocatable(),
                      ring + XFER_CHUNK + XFER_WINDOW * BT_MTU);
    if (size < XFER_MIN || (o->xfer = core_alloc(size)) <= 0) {
        o->xfer = 0;
        logf("bt: obex no transfer buffer");
        return;
    }
    core_pin(o->xfer);
    uint8_t *p = core_get_data(o->xfer);
    ring = MIN(ring, size / 3) & ~(XFER_ALIGN - 1);
    bt_rx_ring(p, ring);
    o->stage = p + ring;
    o->stage_size = size - ring;
    size_t ahead = MIN(XFER_WINDOW * BT_MTU, o->stage_size / 2);
    o->chunk = MIN(XFER_CHUNK, o->stage_size - ahead) & ~(SECTOR - 1);
    memcpy(o->stage, o->buf + STAGE_AT, o->held);
    logf("bt: obex transfer buffer %lu: ring %lu, chunk %lu",
         (unsigned long)size, (unsigned long)ring, (unsigned long)o->chunk);
}

/* Back to the ring at rest: no file arrives, nothing more of a packet,
 * and the sender may send no more than the ring at rest takes */
static void xfer_release(struct obex *o)
{
    if (!o->xfer)
        return;
    bt_rx_ring(NULL, 0);
    o->xfer = core_free(o->xfer);
    stage_at_rest(o);
}

/* The next request: nothing of it read yet */
static void request_done(struct obex *o)
{
    o->ready = false;
    o->bad = false;
    o->body = false;
    o->target = false;
    o->got = 0;
    o->len = 0;
    o->hstate = HS_ID;
}

/* At a Put's body or end, with nothing being received: the file it
 * offers goes to the apps, its answer waiting for theirs */
static void offer(struct obex *o)
{
    uint8_t rsp = 0;
    if (!name_decode(o, o->name_len))
        rsp = RSP_BAD_REQUEST;
    else if (o->ready && (op(o) & OP_FINAL) && !o->body)
        rsp = RSP_FORBIDDEN;        /* a Put that deletes */
    else if (bt->usb)
        rsp = RSP_UNAVAILABLE;      /* the disk is not ours */
    if (rsp) {
        o->state = OBEX_DROP;
        o->stop = rsp;
        unhold(o);
        return;
    }
    o->id++;
    o->state = OBEX_OFFER;
    o->done = 0;
    o->answer = ANSWER_NONE;
    o->cancel = false;
    o->offered = current_tick;
    struct bt_key *k = bt_key_find(&bt->link.addr);
    o->paired = k && (k->type & BT_KEY_TRUSTED) &&
                (bt->link.flags & LF_ENCRYPT);
    logf("bt: obex offer %u: %s, %lu bytes", o->id, name_buf(o),
         (unsigned long)o->size);
    button_queue_post_remove_head(SYS_BT_FILE_OFFER, 0);
    bt_timer(T_OBEX, REPOST);
}

/* The apps answered the offer */
static void answer(struct obex *o)
{
    uint8_t a = o->answer;
    o->answer = ANSWER_NONE;
    if (o->state != OBEX_OFFER)
        return;
    if (a != ANSWER_ACCEPT) {
        object_stop(o, RSP_FORBIDDEN);
        unhold(o);
        return;
    }
    o->state = OBEX_RECEIVE;        /* the apps look while the card works */
    o->fill = 0;
    o->heard = current_tick;
    bt_timer(T_OBEX, SILENCE);
    if (bt->link.flags & LF_ENCRYPT)
        bt_key_mark(&bt->link.addr, BT_KEY_TRUSTED, true);
    o->fd = open(path_buf(o), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (o->fd < 0) {
        logf("bt: obex cannot create %s", path_buf(o));
        object_stop(o, RSP_INTERNAL);
        unhold(o);
        return;
    }
    logf("bt: obex file %u to %s", o->id, path_buf(o));
    xfer_take(o);
    unhold(o);
}

/* The apps cancel the file, offered or arriving */
static void cancel(struct obex *o)
{
    o->cancel = false;
    if (o->state != OBEX_OFFER && o->state != OBEX_RECEIVE)
        return;
    logf("bt: obex file %u cancelled", o->id);
    object_stop(o, RSP_FORBIDDEN);
    unhold(o);
}

/* A Put packet read to its end (not an offer still waiting) */
static void put_done(struct obex *o)
{
    bool final = op(o) & OP_FINAL;
    uint8_t rsp;
    switch (o->state) {
    case OBEX_IDLE:                 /* its headers are in: offer it */
        offer(o);
        if (o->state == OBEX_OFFER)
            return;                 /* answered once the apps have */
        rsp = o->stop;
        o->state = OBEX_IDLE;
        break;
    case OBEX_RECEIVE:
        if (o->bad) {
            object_end(o, BT_FILE_FAILED);
            rsp = RSP_BAD_REQUEST;
        } else if (!final) {
            rsp = RSP_CONTINUE;
        } else {
            flush(o, true);
            if (o->state != OBEX_RECEIVE) {     /* not written */
                rsp = o->stop;
                o->state = OBEX_IDLE;
                break;
            }
            bool whole = !o->size || o->done == o->size;
            rsp = object_end(o, whole ? BT_FILE_DONE : BT_FILE_FAILED) ==
                  BT_FILE_DONE ? RSP_SUCCESS :
                  whole ? RSP_INTERNAL : RSP_BAD_REQUEST;
        }
        break;
    default:                        /* OBEX_DROP */
        rsp = o->stop;
        o->state = OBEX_IDLE;
        break;
    }
    request_done(o);
    respond(o, rsp);
}

/* Answer the request read to its end: with no memory, "busy" to all but
 * the end of the connection. Any request but Put ends a file. */
static void request(struct obex *o)
{
    uint8_t code = op(o);
    if (is_put(o) && o->buf) {
        put_done(o);
        return;
    }
    request_done(o);
    if (o->state != OBEX_IDLE)
        logf("bt: obex file %u broken off (%02x)", o->id, code);
    object_end(o, BT_FILE_FAILED);
    if (code == OP_DISCONNECT || code == OP_ABORT) {
        respond(o, RSP_SUCCESS);
    } else if (code == OP_CONNECT) {
        respond_connect(o, !o->buf || o->target ? RSP_UNAVAILABLE :
                           RSP_SUCCESS);
    } else {
        respond(o, o->buf ? RSP_NOT_IMPLEMENTED : RSP_UNAVAILABLE);
    }
}

/* Take a connection: one at a time, and not before the last one's file is
 * cleared away */
bool obex_accept(void)
{
    struct obex *o = &bt->obex;
    return !o->connected && !o->handle && o->fd < 0;
}

/* The connection opened: memory for its requests, if there is some to
 * spare (else it is told busy) */
void obex_open(bool checked)
{
    struct obex *o = &bt->obex;
    o->connected = true;
    o->checked = checked;
    /* a computer that calls to send a file need not become the headset */
    if (!bt->av.sig) {
        bt_timer(T_AVDTP, 0);
        if (!(bt->link.flags & LF_BONDED))      /* paired just now */
            bt_key_mark(&bt->link.addr, BT_KEY_SENDER, true);
    }
    o->resp_len = 0;
    o->state = OBEX_IDLE;
    o->hold = false;
    o->held = 0;
    request_done(o);
    /* not by shrinking others (the playback buffer) */
    if (core_allocatable() >= BUF_SIZE) {
        o->handle = core_alloc(BUF_SIZE);
        if (o->handle > 0) {
            core_pin(o->handle);
            o->buf = core_get_data(o->handle);
            stage_at_rest(o);
        } else {
            o->handle = 0;
        }
    }
    logf("bt: obex connection%s", o->buf ? "" : ", no memory: busy");
}

void obex_rx(const uint8_t *p, size_t len)
{
    struct obex *o = &bt->obex;
    o->heard = current_tick;
    parse(o, p, len);
}

/* May ertm.c hand over len bytes now? Else the client sends them again. */
bool obex_takes(size_t len)
{
    struct obex *o = &bt->obex;
    return !o->hold && (o->state != OBEX_RECEIVE ||
                        o->stage_size - o->fill >= len);
}

/* RFCOMM: the frames the client may send now, as the ring takes them: none
 * while a request's answer or an offer's waits; else the rest of the
 * packet (REST_CREDITS while its length or an offer's headers are still
 * to come), as far as the stage has room. Between a file's packets, so
 * with its Continue, the next packet's, as far as the file's length goes
 * (its last packet, of its last bytes, then leaves none over): the sender
 * need not wait for them after its first frame. A sender that breaks the
 * file off there (Abort, Connect) keeps the rest, and the transfer
 * buffer stays until it used them. */
unsigned int obex_credits(void)
{
    struct obex *o = &bt->obex;
    size_t mtu = bt->rfcomm.mtu;
    size_t window = (bt->rx_size - BT_RX_EVENT_ROOM) / BT_RX_FRAME;
    window = window > 2 ? MIN(window - 2, XFER_WINDOW) : 1;
    size_t left;
    if (!o->connected || o->ready || o->hold)
        return 0;
    if (o->state == OBEX_RECEIVE && !o->len)
        left = o->size ? (o->size > o->done ? o->size - o->done : 0) +
                         PKT_HDR + HI_LEN_HDR : MAX_PACKET;
    else if (!o->len || o->state == OBEX_IDLE)
        return REST_CREDITS;
    else
        left = o->len - o->got;
    unsigned int frames = (MIN(left, MAX_PACKET) + mtu - 1) / mtu;
    if (o->state == OBEX_RECEIVE)
        frames = MIN(frames, (o->stage_size - o->fill) / mtu);
    return MIN(frames, window);
}

void obex_writable(void)
{
    struct obex *o = &bt->obex;
    if (o->resp_len)
        send_resp(o, o->resp_len);
}

/* The connection is gone; obex_run() clears its file and memory away */
void obex_closed(void)
{
    struct obex *o = &bt->obex;
    o->connected = false;
}

/* The thread's top level: the end of the connection, the apps' answer,
 * an offer, a request to answer (before the stage is written: a Continue
 * lets the sender go on meanwhile), the stage to write; then credits */
void obex_run(void)
{
    struct obex *o = &bt->obex;
    if (!o->connected) {
        if (o->state == OBEX_OFFER || o->state == OBEX_RECEIVE)
            logf("bt: obex file %u cut off", o->id);
        object_end(o, BT_FILE_FAILED);
        o->hold = false;
        o->held = 0;
        request_done(o);
        xfer_release(o);
        if (o->handle) {
            o->buf = NULL;
            o->handle = core_free(o->handle);
        }
        return;
    }
    if (o->answer)
        answer(o);
    if (o->cancel)
        cancel(o);
    if (o->hold && o->state == OBEX_IDLE)
        offer(o);
    if (o->ready && o->state != OBEX_OFFER)
        request(o);
    if (o->state == OBEX_RECEIVE && o->fill >= o->chunk)
        flush(o, false);
    if (o->state == OBEX_IDLE &&
        (o->checked || bt->rfcomm.rx_credits <= REST_CREDITS))
        xfer_release(o);
    if (!o->checked && o->connected)
        rfcomm_credit();
}

/* T_OBEX: the offer goes to the apps again; unanswered for too long,
 * the sender hears that we are busy. During a file: a sender that went
 * silent loses the connection. */
void obex_timer(void)
{
    struct obex *o = &bt->obex;
    if (o->state == OBEX_IDLE || !o->connected)
        return;                     /* gone: obex_run() clears it */
    if (o->state != OBEX_OFFER) {
        long left = o->heard + SILENCE - current_tick;
        if (left > 0) {
            bt_timer(T_OBEX, left);
        } else {
            logf("bt: obex: the sender went silent");
            disconnect(o);
        }
        return;
    }
    if (current_tick - o->offered >= BT_FILE_ANSWER_TIME * HZ) {
        logf("bt: obex offer %u unanswered", o->id);
        object_stop(o, RSP_UNAVAILABLE);
        unhold(o);
        return;
    }
    button_queue_post_remove_head(SYS_BT_FILE_OFFER, 0);
    bt_timer(T_OBEX, REPOST);
}

/* USB takes the disk, or the player powers off: the file goes first */
void obex_file_stop(void)
{
    struct obex *o = &bt->obex;
    if (o->state != OBEX_OFFER && o->state != OBEX_RECEIVE)
        return;
    logf("bt: obex file %u stopped", o->id);
    object_stop(o, RSP_UNAVAILABLE);
    if (o->connected)
        unhold(o);
}

/* Power-off, with the links down or not: the file goes, the memory too */
void obex_shutdown(void)
{
    obex_closed();
    obex_run();
}

/* Public API (any thread; the thread acts on the answers) */

/* The object of offer id, if it has not ended: offered (until answered),
 * else arriving */
static struct obex *live(unsigned int id)
{
    struct obex *o = bt ? &bt->obex : NULL;
    return o && o->id && o->id == id &&
           (o->state == OBEX_OFFER || o->state == OBEX_RECEIVE) ? o : NULL;
}

bool bt_file_info(unsigned int id, struct bt_file *f)
{
    struct obex *o = bt ? &bt->obex : NULL;
    if (!o || !o->id)
        return false;
    if (!id)
        id = o->id;
    f->id = id;
    if (live(id)) {
        f->state = o->state == OBEX_RECEIVE || o->answer == ANSWER_ACCEPT ?
                   BT_FILE_RECEIVING : o->answer || o->cancel ?
                   BT_FILE_FAILED : BT_FILE_OFFERED;
        f->size = o->size;
        f->done = o->done;
        f->checked = o->checked;
    } else if (id == o->last_id) {
        f->state = o->last_state;
        f->size = o->last_size;
        f->done = o->last_done;
        f->checked = o->last_checked;
    } else {
        return false;
    }
    strlcpy(f->name, o->buf && id == o->id ? name_buf(o) : "",
            sizeof f->name);
    device_name(f->device);
    f->paired = o->paired && id == o->id;
    return true;
}

static bool post_answer(unsigned int id, uint8_t a)
{
    struct obex *o = live(id);
    if (!o || o->state != OBEX_OFFER || o->answer || o->cancel)
        return false;
    o->answer = a;
    queue_post(&bt->queue, BT_MSG_FILE, 0);
    return true;
}

bool bt_file_accept(unsigned int id, const char *path)
{
    struct obex *o = live(id);
    if (!o || o->state != OBEX_OFFER || o->answer || o->cancel)
        return false;
    strlcpy(path_buf(o), path, MAX_PATH);
    return post_answer(id, ANSWER_ACCEPT);
}

void bt_file_reject(unsigned int id)
{
    post_answer(id, ANSWER_REJECT);
}

/* Whatever answer is still on its way: a cancel is never lost */
void bt_file_cancel(unsigned int id)
{
    struct obex *o = live(id);
    if (o) {
        o->cancel = true;
        queue_post(&bt->queue, BT_MSG_FILE, 0);
    }
}
