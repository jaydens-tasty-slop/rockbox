/* SPDX-License-Identifier: GPL-2.0-or-later */
/* OBEX object push client: files we send to a computer or phone. The apps
 * start a connection to a device (bt_push_start()), send files on it one
 * at a time (bt_push_file()) and end it (bt_push_end()). There is one ACL
 * link, so a headset's is closed first; once the receiver's has gone, for
 * whatever reason, the headset is called again (push_gone()). On the
 * receiver's link we ask its SDP server for its object push service, open a
 * channel to it and connect OBEX: one with checksums (ertm.c), if it has
 * that and it opens, else RFCOMM's. A file goes as Put packets as large as
 * the receiver takes: Name, Length and as much of the body as fits in the
 * first, the body in the rest. The answer to the first packet takes the
 * file or declines it; a cancel sends Abort after the answer to the packet
 * under way (before the file is taken, it hangs up).
 *
 * It runs in the memory playback gave up (the apps stop it first): one
 * buffer holds struct push and the packet, whose body is read from the
 * file straight into place, the next packet's while the receiver answers
 * the last. Each frame goes out from the packet itself, its headers written
 * over the end of the frame before (rfcomm_send_frame(), ertm.c), as long
 * as the controller has room: a link that fades holds it up, not the
 * thread. */
#include "file.h"       /* first: the simulator renames open, read, close */
#include "bt.h"
#include "obex.h"
#include <string.h>
#include "core_alloc.h"
#include "rbunicode.h"
#include "system.h"

#define NAME_UNITS_MAX  255     /* UTF-16 units of a name (FAT's longest) */
#define ID_HDR          5       /* Connection Id: identifier, 4 bytes */
#define LENGTH_HDR      5       /* Length: identifier, 4 bytes */
#define HDR_MAX         (PKT_HDR + ID_HDR + HI_LEN_HDR + \
                         2 * (NAME_UNITS_MAX + 1) + LENGTH_HDR + HI_LEN_HDR)
#define MIN_PACKET      255     /* the least an OBEX peer may say it takes */
#define BODY_ALIGN      32      /* the body's start: DMA, cache lines */
#define BODY_MIN        4096    /* less room: no send */
#define SECTOR          512     /* bodies keep the file's reads aligned */
#define RSP_KEEP        16      /* response bytes kept: Connect's fields
                                 * and a Connection Id */

/* Waits (T_PUSH) */
#define CONNECT_TIME    (45 * HZ)   /* the headset's link closed, paging,
                                     * pairing (a phone's user may confirm
                                     * it), SDP, RFCOMM, Connect */
#define ANSWER_TIME     (90 * HZ)   /* the receiver's user takes the file */
#define REPLY_TIME      (20 * HZ)   /* any other answer, or credits */
#define CLOSE_TIME      (5 * HZ)    /* after a cancel; to Disconnect */

struct push {
    bool has_id;                /* the receiver gave a Connection Id */
    bool taken;                 /* the receiver took the file */
    bool stopping;              /* the cancel was seen */
    bool final;                 /* the packet (pkt) is the file's last */
    bool next;                  /* the packet is the next one, not sent yet */
    bool rsp_in;                /* a whole response is in rsp */
    uint16_t max;               /* the receiver's largest packet */
    uint32_t conn_id;
    const char *path;           /* the file asked for (the apps keep it) */
    int fd;
    uint32_t size, read, done;  /* the file's bytes: read, sent */
    uint8_t *body;              /* bodies are read to here, */
    size_t room;                /* ...this much at most */
    uint8_t *pkt;               /* the packet in the buffer: */
    size_t len, sent;           /* ...its bytes, those sent, */
    size_t body_len;            /* ...its body's */
    uint16_t rsp_len, rsp_got;  /* the response being read */
    uint8_t rsp[RSP_KEEP];
};

#define FRAME_END       2       /* after the last frame: its checksum */
#define BUF_MIN         (sizeof(struct push) + RFCOMM_HEADROOM + HDR_MAX + \
                         BODY_ALIGN + BODY_MIN + FRAME_END)
#define BUF_MAX         (BUF_MIN - BODY_MIN + MAX_PACKET)

/* The file and the buffer go */
static void release(struct bt_sender *s)
{
    struct push *p = s->p;
    bt_timer(T_PUSH, 0);
    s->waiting = false;
    s->p = NULL;
    if (p)
        bt->ertm.tx = NULL;
    if (p && p->fd >= 0)
        close(p->fd);
    if (s->handle)
        s->handle = core_free(s->handle);
}

/* The connection is over: its link goes too, or the call that waits for
 * the headset's to go; push_gone() follows */
static void finish(struct bt_sender *s, uint8_t result)
{
    logf("bt: push ends in phase %u: %u", s->phase, result);
    release(s);
    s->result = result;
    s->phase = PUSH_CLOSING;
    if (s->mine)
        hci_disconnect();
    else
        push_gone();
}

/* The link is gone, or was not made: whoever closes it connects to the
 * headset next (link_down() in hci.c), if there was one */
void push_gone(void)
{
    struct bt_sender *s = &bt->push;
    if (s->phase < PUSH_END)
        s->result = s->phase <= PUSH_LINK ? BT_PUSH_UNREACHABLE : BT_PUSH_LOST;
    release(s);
    s->mine = false;
    s->phase = PUSH_NONE;
    /* paged at once, and as often afterwards as if there had been no send
     * (page_failed(), or the re-paging that goes on) */
    bt->connect_pending = s->back;
    bt->repages = s->repages;
    bt_timer(T_REPAGE, s->back && s->repages ? REPAGE_PERIOD : 0);
    if (s->back)
        bt->connect_addr = bt->lost_addr = s->headset;
}

/* The file is over: its result, ready for the next */
static void file_end(struct bt_sender *s, struct push *p, uint8_t result)
{
    logf("bt: push file %u: result %u, %lu of %lu bytes", s->files + 1,
         result, (unsigned long)p->done, (unsigned long)p->size);
    if (s->checked)
        logf("bt: push: %u frames sent again, %u damaged ones came",
             bt->ertm.resent, bt->ertm.damaged);
    if (p->fd >= 0)
        close(p->fd);
    p->fd = -1;
    p->path = NULL;
    s->files++;
    s->result = result;
    s->phase = PUSH_READY;
    bt_timer(T_PUSH, 0);
}

/* A request with no headers but the Connection Id (Abort, Disconnect),
 * or Connect with its fields, put in front of the body room */
static void request(struct push *p, uint8_t op)
{
    size_t len = PKT_HDR + (op == OP_CONNECT ? CONNECT_FIELDS :
                            p->has_id ? ID_HDR : 0);
    uint8_t *q = p->pkt = p->body - len;
    *q++ = op;
    put_be16(q, len);
    q += 2;
    if (op == OP_CONNECT) {
        *q++ = OBEX_VERSION;
        *q++ = 0;                   /* flags */
        put_be16(q, MAX_PACKET);
    } else if (p->has_id) {
        *q++ = HI_CONNECTION;
        put_be32(q, p->conn_id);
    }
    p->len = len;
    p->body_len = 0;
    p->sent = 0;
    p->next = false;
    bt_timer(T_PUSH, op == OP_CONNECT ? REPLY_TIME : CLOSE_TIME);
}

/* The path's file name as UTF-16BE at q (none if q is NULL): its units */
static size_t name_utf16(const char *path, uint8_t *q)
{
    const unsigned char *c = (const unsigned char *)strrchr(path, '/') + 1;
    size_t n = 0;
    while (*c && n < NAME_UNITS_MAX) {
        ucschar_t u;
        c = utf8decode(c, &u);
#ifdef UNICODE32
        if (u >= 0x10000) {
            if (n + 2 > NAME_UNITS_MAX)
                break;
            u -= 0x10000;
            if (q)
                put_be16(q + 2 * n, 0xd800 | (u >> 10));
            n++;
            u = 0xdc00 | (u & 0x3ff);
        }
#endif
        if (q)
            put_be16(q + 2 * n, u);
        n++;
    }
    return n;
}

/* The file's next Put packet: its body read straight into place, Name and
 * Length in front of the first's. False if the file would not read (it is
 * closed: no later packet reads either) or the receiver's packets are too
 * small. */
static bool build(struct push *p, bool first)
{
    size_t name = first ? HI_LEN_HDR + 2 * (name_utf16(p->path, NULL) + 1) : 0;
    size_t hdr = PKT_HDR + (p->has_id ? ID_HDR : 0) +
                 (first ? name + LENGTH_HDR : 0) + HI_LEN_HDR;
    if (hdr > p->max || (hdr == p->max && p->read < p->size))
        return false;               /* no byte of the body would fit */
    size_t room = MIN(p->room, p->max - hdr);
    if (room >= SECTOR)
        room &= ~(SECTOR - 1);
    size_t n = MIN(room, p->size - p->read);
    if (n && read(p->fd, p->body, n) != (ssize_t)n) {
        close(p->fd);
        p->fd = -1;
        return false;
    }
    p->read += n;
    p->final = p->read == p->size;

    uint8_t *q = p->pkt = p->body - hdr;
    *q++ = p->final ? OP_PUT | OP_FINAL : OP_PUT;
    put_be16(q, hdr + n);
    q += 2;
    if (p->has_id) {
        *q++ = HI_CONNECTION;
        put_be32(q, p->conn_id);
        q += 4;
    }
    if (first) {
        *q++ = HI_NAME;
        put_be16(q, name);
        name_utf16(p->path, q + 2);
        q += name - 1;
        q[-2] = q[-1] = 0;          /* its NUL */
        *q++ = HI_LENGTH;
        put_be32(q, p->size);
        q += 4;
    }
    *q++ = p->final ? HI_END_OF_BODY : HI_BODY;
    put_be16(q, HI_LEN_HDR + n);
    p->len = hdr + n;
    p->body_len = n;
    p->sent = 0;
    p->next = true;
    return true;
}

/* The apps asked for a file: open it and offer it */
static void file_start(struct bt_sender *s, struct push *p)
{
    p->taken = p->stopping = false;
    p->size = p->read = p->done = 0;
    p->fd = bt->usb ? -1 : open(p->path, O_RDONLY);
    off_t size = p->fd >= 0 ? ffilesize(p->fd) : -1;    /* -: over 2 GB */
    p->size = MAX(size, 0);
    if (size < 0 || !build(p, true)) {
        file_end(s, p, BT_PUSH_FAILED);
        return;
    }
    logf("bt: push file %u: %s, %lu bytes", s->files + 1, p->path,
         (unsigned long)p->size);
    p->next = false;
    s->phase = PUSH_PUT;
    bt_timer(T_PUSH, ANSWER_TIME);
}

/* The packet's RFCOMM frames, as far as the receiver's credits and the
 * controller's go: either's next ones wake the thread. Returns the bytes
 * sent so far. */
static size_t rfcomm_packet(struct bt_sender *s, struct push *p)
{
    struct rfcomm *r = &bt->rfcomm;
    size_t mtu = MIN(r->mtu, r->l2->rmtu - RFCOMM_OVERHEAD), sent = p->sent;
    while (sent < p->len && (!r->cfc || r->tx_credits)) {
        size_t n = MIN(p->len - sent, mtu);
        s->waiting = true;
        if ((size_t)bt->acl_credits * bt->acl_mtu <
            n + RFCOMM_OVERHEAD + L2CAP_HDR)
            break;
        s->waiting = false;
        if (!rfcomm_send_frame(p->pkt + sent, n)) {
            finish(s, BT_PUSH_LOST);
            break;
        }
        sent += n;
    }
    return sent;
}

/* The packet's next frames. With checksums, a byte is sent once it is
 * acknowledged: the packet stays in the buffer until all are. */
static void send_frames(struct bt_sender *s, struct push *p)
{
    if (p->sent == p->len)
        return;                     /* only its answer is to come */
    size_t sent = s->checked ? ertm_packet(p->pkt, p->len) :
                               rfcomm_packet(s, p), was = p->sent;
    if (!s->p)
        return;                     /* it failed */
    p->sent = sent;
    if (s->phase != PUSH_PUT || p->sent == was)
        return;
    size_t hdr = p->len - p->body_len;
    p->done = p->read - p->body_len + (p->sent > hdr ? p->sent - hdr : 0);
    if (p->taken && !p->stopping)
        bt_timer(T_PUSH, REPLY_TIME);
}

/* The Connection Id among Connect's response headers, if kept */
static void connection_id(struct push *p)
{
    size_t kept = MIN(p->rsp_len, RSP_KEEP);
    for (size_t i = CONNECT_RSP; i + ID_HDR <= kept; ) {
        uint8_t hi = p->rsp[i];
        if (hi == HI_CONNECTION) {
            p->conn_id = get_be32(p->rsp + i + 1);
            p->has_id = true;
            return;
        }
        if ((hi & HI_KIND_MASK) < HI_BYTE)
            return;                 /* a longer header: not kept */
        i += (hi & HI_KIND_MASK) == HI_BYTE ? 2 : 5;
    }
}

/* The answer to a Put packet */
static void put_answer(struct bt_sender *s, struct push *p, uint8_t code)
{
    bool last = !p->next && p->final;   /* the next one, read already,
                                         * is not */
    if (code == RSP_CONTINUE && !last) {
        p->taken = true;
        if (!s->cancel && (p->next || build(p, false))) {
            p->next = false;
            bt_timer(T_PUSH, REPLY_TIME);
        } else {                    /* cancelled, or it would not read */
            request(p, OP_ABORT);
            s->phase = PUSH_ABORT;
        }
    } else if (code == RSP_SUCCESS && last) {
        p->done = p->size;
        file_end(s, p, BT_PUSH_OK);
    } else {
        logf("bt: push put answered %02x", code);
        file_end(s, p, p->taken ? BT_PUSH_FAILED : BT_PUSH_DECLINED);
    }
}

/* The answer to the request sent */
static void answer(struct bt_sender *s, struct push *p)
{
    uint8_t code = p->rsp[0];
    if (!p->next && p->sent < p->len) {     /* early */
        if (code != RSP_CONTINUE && code != RSP_SUCCESS)
            finish(s, p->taken ? BT_PUSH_FAILED : BT_PUSH_DECLINED);
        return;                     /* else acted on once all is sent */
    }
    p->rsp_in = false;
    p->rsp_got = 0;
    switch (s->phase) {
    case PUSH_CONNECT:
        if (code != RSP_SUCCESS || p->rsp_len < CONNECT_RSP) {
            logf("bt: push connect answered %02x", code);
            finish(s, BT_PUSH_NO_SERVICE);
            break;
        }
        p->max = MAX(get_be16(p->rsp + 5), MIN_PACKET);
        if (s->checked)
            p->max = MIN(p->max, bt->ertm.c->rmtu);
        connection_id(p);
        logf("bt: push connected: packets up to %u bytes", p->max);
        s->phase = PUSH_READY;
        bt_timer(T_PUSH, 0);
        break;
    case PUSH_PUT:
        put_answer(s, p, code);
        break;
    case PUSH_ABORT:
        file_end(s, p, s->cancel ? BT_PUSH_CANCELLED : BT_PUSH_FAILED);
        break;
    case PUSH_END:
        finish(s, s->result);
        break;
    }
}

static bool same(const bt_addr_t *a, const bt_addr_t *b)
{
    return !memcmp(a, b, sizeof *a);
}

/* A computer or a phone (the class's major device class) */
static bool file_device(uint32_t cod)
{
    unsigned int major = cod >> 8 & 0x1f;
    return major == 1 || major == 2;
}

/* The device to call again afterwards: that of the link, if it is the
 * audio or input device in use, another one than the receiver that we
 * page, or one that called us and is not there for files; or the one
 * being paged again, whose link was lost */
static void find_headset(struct bt_sender *s)
{
    const struct bt_link *l = &bt->link;
    const struct bt_key *k = bt_key_find(&l->addr);
    bool again = bt->timers[T_REPAGE] && bt->repages < REPAGE_STOP &&
                 !same(&bt->lost_addr, &s->addr);
    if (l->state == LINK_PAGING || l->state == LINK_UP)
        s->back = bt_status() >= BT_STATUS_CONNECTED ||
                  (!same(&l->addr, &s->addr) &&
                   ((l->flags & LF_OUTGOING) ||
                    (k && !(k->type & (BT_KEY_SENDER | BT_KEY_HOST)) &&
                     !file_device(l->cod))));
    s->headset = s->back ? l->addr : bt->lost_addr;
    again = again && same(&s->headset, &bt->lost_addr);
    s->back |= again;
    s->repages = again ? MAX(bt->repages, 1) : 0;
    bt_timer(T_REPAGE, 0);
}

/* The apps' bt_push_start(): the buffer, then the link, a headset's (or
 * an input device's) closed first */
static void start(struct bt_sender *s)
{
    struct bt_link *l = &bt->link;
    size_t size = MIN(core_allocatable(), BUF_MAX);
    s->phase = PUSH_NONE;
    s->result = bt->up ? BT_PUSH_CANCELLED : BT_PUSH_FAILED;
    if (s->cancel || s->end || !bt->up)
        return;
    s->result = BT_PUSH_NO_MEMORY;
    if (size < BUF_MIN || (s->handle = core_alloc(size)) <= 0) {
        s->handle = 0;
        return;
    }
    s->result = BT_PUSH_OK;
    core_pin(s->handle);
    struct push *p = s->p = core_get_data(s->handle);
    memset(p, 0, sizeof *p);
    p->fd = -1;
    p->body = (uint8_t *)ALIGN_UP((uintptr_t)(p + 1) + RFCOMM_HEADROOM +
                                  HDR_MAX, BODY_ALIGN);
    p->room = (uint8_t *)p + size - FRAME_END - p->body;
    s->phase = PUSH_LINK;
    bt_timer(T_PUSH, CONNECT_TIME);
    find_headset(s);
    if (l->state == LINK_NONE) {
        hci_connect(&s->addr);
    } else {                        /* even if it is the receiver's */
        bt->connect_addr = s->addr;
        bt->connect_pending = true;
        hci_disconnect();
    }
}

/* A link that comes up, but not the one to the receiver, or too late */
bool push_unwanted(void)
{
    const struct bt_sender *s = &bt->push;
    return push_active() && (!s->mine || s->phase == PUSH_CLOSING);
}

/* The link is encrypted: the receiver's object push channel, please */
void push_secured(void)
{
    struct bt_sender *s = &bt->push;
    if (s->phase != PUSH_LINK)
        return;
    s->phase = PUSH_SDP;
    sdp_find_channel();
    if (!bt->sdp_query)
        finish(s, BT_PUSH_FAILED);
}

/* RFCOMM's channel, if the receiver has one */
static void open_rfcomm(struct bt_sender *s)
{
    uint8_t channel = bt->hfp.hf_channel;       /* sdp.c found it */
    s->psm = 0;
    bt_timer(T_PUSH, CONNECT_TIME);
    if (!channel)
        finish(s, BT_PUSH_NO_SERVICE);
    else if (!rfcomm_connect(channel))
        finish(s, BT_PUSH_FAILED);
}

/* Our SDP query closed: open the channel it found, the one with checksums
 * first. If the link went, push_gone() follows. */
void push_sdp_done(void)
{
    struct bt_sender *s = &bt->push;
    if (s->phase != PUSH_SDP || bt->link.state != LINK_UP)
        return;
    logf("bt: push sdp: object push channel %u, psm %04x",
         bt->hfp.hf_channel, s->psm);
    s->phase = PUSH_CHANNEL;
    bt_timer(T_PUSH, REPLY_TIME);
    /* odd, its high byte even, and not one of the fixed ones */
    if ((s->psm & 0x0101) != 1 || s->psm < 0x1000 ||
        !(s->chan = l2cap_open(s->psm)))
        open_rfcomm(s);
}

/* The data channel is open: Connect. A computer or phone that is not the
 * audio device now is not called as one at power-on from here on, until
 * audio plays to it. */
void push_open(void)
{
    struct bt_sender *s = &bt->push;
    if (s->phase != PUSH_CHANNEL)
        return;
    if (file_device(bt->link.cod) &&
        !(s->back && same(&s->headset, &s->addr)))
        bt_key_mark(&s->addr, BT_KEY_SENDER, true);
    s->checked = s->psm;
    request(s->p, OP_CONNECT);
    s->phase = PUSH_CONNECT;
}

/* The data channel is gone (refused, closed) */
void push_closed(void)
{
    struct bt_sender *s = &bt->push;
    if (s->phase < PUSH_CHANNEL || s->phase == PUSH_CLOSING ||
        bt->link.state != LINK_UP)
        return;
    if (s->phase == PUSH_CHANNEL && s->psm) {
        logf("bt: push: no channel with checksums");
        open_rfcomm(s);
        return;
    }
    finish(s, s->phase == PUSH_CHANNEL ? BT_PUSH_NO_SERVICE :
              s->phase == PUSH_END ? s->result : BT_PUSH_LOST);
}

/* A response's bytes: kept (RSP_KEEP of them) until it is whole */
void push_rx(const uint8_t *data, size_t len)
{
    struct push *p = bt->push.p;
    while (p && len-- && !p->rsp_in) {
        if (p->rsp_got < RSP_KEEP)
            p->rsp[p->rsp_got] = *data;
        data++;
        if (++p->rsp_got == PKT_HDR)
            p->rsp_len = MAX(get_be16(p->rsp + 1), PKT_HDR);
        p->rsp_in = p->rsp_got >= PKT_HDR && p->rsp_got == p->rsp_len;
    }
}

/* A request is out or going: its frames to send, its answer awaited */
static bool requesting(const struct bt_sender *s)
{
    return s->p && s->phase >= PUSH_CONNECT && s->phase <= PUSH_END &&
           s->phase != PUSH_READY;
}

/* The apps cancelled: true if that ended the connection. A file that is
 * taken ends at its next answer, which may not take long now. */
static bool cancelled(struct bt_sender *s, struct push *p)
{
    if (s->phase == PUSH_READY) {
        s->cancel = false;
        if (p->path)
            file_end(s, p, BT_PUSH_CANCELLED);
    } else if (s->phase < PUSH_READY || (s->phase == PUSH_PUT && !p->taken)) {
        finish(s, BT_PUSH_CANCELLED);
        return true;
    } else if (s->phase == PUSH_PUT && !p->stopping) {
        p->stopping = true;
        bt_timer(T_PUSH, CLOSE_TIME);
    }
    return false;
}

/* The thread's top level: the apps' requests, the frames to send and the
 * answers to act on; the next packet read while the receiver answers the
 * last */
void push_run(void)
{
    struct bt_sender *s = &bt->push;
    if (s->phase == PUSH_START)
        start(s);
    struct push *p = s->p;
    if (!p || (s->cancel && cancelled(s, p)))
        return;
    if (s->end && s->phase != PUSH_END) {
        if (s->phase != PUSH_READY) {
            finish(s, BT_PUSH_CANCELLED);
            return;
        }
        request(p, OP_DISCONNECT);
        s->phase = PUSH_END;
    }
    if (s->phase == PUSH_READY && p->path)
        file_start(s, p);
    /* the request's frames; its answer (which may start the next
     * packet: its first frames); the next packet read meanwhile */
    if (requesting(s) && !p->next)
        send_frames(s, p);
    if (requesting(s) && p->rsp_in)
        answer(s, p);
    if (requesting(s) && !p->next && p->sent < p->len)
        send_frames(s, p);
    if (s->phase == PUSH_PUT && !p->next && p->sent == p->len && !p->final &&
        !s->cancel && !p->rsp_in)
        build(p, false);            /* if not, the answer finds out */
}

/* T_PUSH: the step under way took too long */
void push_timer(void)
{
    struct bt_sender *s = &bt->push;
    struct push *p = s->p;
    if (!p)
        return;
    if (s->phase == PUSH_CHANNEL && s->psm) {
        l2cap_close(s->chan);       /* no answer: push_closed() */
        return;
    }
    finish(s, s->phase == PUSH_END ? s->result :
              s->cancel ? BT_PUSH_CANCELLED :
              s->phase < PUSH_READY ? BT_PUSH_UNREACHABLE :
              s->phase == PUSH_PUT && !p->taken ? BT_PUSH_DECLINED :
              BT_PUSH_FAILED);
}

/* USB takes the disk, or the player powers off (then the headset is not
 * called again): the file goes */
void push_stop(bool off)
{
    struct bt_sender *s = &bt->push;
    if (off)
        s->back = false;
    if (s->p)
        finish(s, BT_PUSH_FAILED);
}

/* Public API (any thread; the thread acts on the requests) */

bool bt_push_start(const bt_addr_t *addr)
{
    if (!bt || !bt->up || bt->push.phase != PUSH_NONE || link_open() ||
        remote_open())
        return false;
#ifdef HAVE_BT_FILES
    if (bt->obex.connected || bt->obex.handle)
        return false;               /* a file arrives */
#endif
    struct bt_sender *s = &bt->push;
    memset(s, 0, sizeof *s);
    s->addr = *addr;
    s->phase = PUSH_START;
    queue_post(&bt->queue, BT_MSG_PUSH, 0);
    return true;
}

bool bt_push_file(const char *path)
{
    if (!bt || bt->push.phase != PUSH_READY || bt->push.p->path)
        return false;
    bt->push.p->path = path;
    queue_post(&bt->queue, BT_MSG_PUSH, 0);
    return true;
}

void bt_push_cancel(void)
{
    if (bt && bt->push.phase != PUSH_NONE) {
        bt->push.cancel = true;
        queue_post(&bt->queue, BT_MSG_PUSH, 0);
    }
}

void bt_push_end(void)
{
    if (bt && bt->push.phase != PUSH_NONE) {
        bt->push.end = true;
        queue_post(&bt->queue, BT_MSG_PUSH, 0);
    }
}

void bt_push_status(struct bt_push *status)
{
    static const uint8_t states[] = {
        [PUSH_NONE] = BT_PUSH_CLOSED, [PUSH_START] = BT_PUSH_CONNECTING,
        [PUSH_LINK] = BT_PUSH_CONNECTING, [PUSH_SDP] = BT_PUSH_CONNECTING,
        [PUSH_CHANNEL] = BT_PUSH_CONNECTING,
        [PUSH_CONNECT] = BT_PUSH_CONNECTING, [PUSH_READY] = BT_PUSH_READY,
        [PUSH_PUT] = BT_PUSH_SENDING, [PUSH_ABORT] = BT_PUSH_SENDING,
        [PUSH_END] = BT_PUSH_ENDING, [PUSH_CLOSING] = BT_PUSH_CLOSED,
    };
    memset(status, 0, sizeof *status);
    status->state = BT_PUSH_CLOSED;
    status->result = BT_PUSH_FAILED;
    if (!bt)
        return;
    const struct push *p = bt->push.p;
    status->state = states[bt->push.phase];
    status->result = bt->push.result;
    status->files = bt->push.files;
    status->checked = bt->push.checked;
    if (p) {
        if (status->state == BT_PUSH_READY && p->path)
            status->state = BT_PUSH_OFFERED;
        if (status->state == BT_PUSH_SENDING && !p->taken)
            status->state = BT_PUSH_OFFERED;
        status->size = p->size;
        status->done = p->done;
    }
}
