/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The plugins' player_link over Bluetooth (bt_link.h).
 *
 * The stack's thread takes messages from `out` and puts what comes into `in`;
 * the plugin's thread does the reverse. A plugin that sits in a menu doesn't
 * empty `in`, and L2CAP can't hold the other side back, so each message
 * begins with a byte that does: how many messages its sender has read so far
 * (the low 8 bits). Nobody has more than QUEUE_MESSAGES unread ones on their
 * way. A message of that byte alone only tells the count.
 */
#include "config.h"
#include <string.h>
#include "player_link.h"
#include "bluetooth.h"
#include "bt_link.h"
#ifdef PLAYER_LINK_NATIVE_TEST
#include "native_kernel.h"
#else
#include "kernel.h"
#include "core_alloc_top.h"
#include "string-extra.h"
#endif

#define QUEUE_MESSAGES  8
#define COUNT_SIZE      1
#define TEXT_MAX        (BT_LINK_MESSAGE_MAX - COUNT_SIZE)

struct message
{
    uint16_t size;
    uint8_t data[TEXT_MAX];
};

struct queue
{
    int first, count;
    struct message messages[QUEUE_MESSAGES];
};

/* Only while a plugin has the link open */
static struct buffers
{
    struct queue out, in;
} *buffers;
static int buffers_handle;

static struct mutex mutex SHAREDBSS_ATTR;       /* for all below */
static bool mutex_ready;
static struct
{
    bool linked;
    bool leaving;               /* hung up here; down() is still to come */
    bool caller;
    bool overrun;               /* they sent more than they may */
    bool handing;               /* on_next()'s last, until it is asked again:
                                 * then the stack counts it as in flight */
    enum player_link_end end;
    char name[PLAYER_LINK_NAME_MAX];
    /* messages, low 8 bits */
    uint8_t sent, they_read;    /* mine to them */
    uint8_t read, told_read;    /* theirs to me */
} peer_link;

/* ---- Queues ---- */

static struct message *queue_place(struct queue *queue)
{
    return &queue->messages[(queue->first + queue->count) % QUEUE_MESSAGES];
}

static bool queue_put(struct queue *queue, const void *data, size_t size)
{
    struct message *message = queue_place(queue);

    if (queue->count == QUEUE_MESSAGES || size > TEXT_MAX)
        return false;
    memcpy(message->data, data, size);
    message->size = size;
    queue->count++;
    return true;
}

static const struct message *queue_first(const struct queue *queue)
{
    return queue->count > 0 ? &queue->messages[queue->first] : NULL;
}

static void queue_drop_first(struct queue *queue)
{
    queue->first = (queue->first + 1) % QUEUE_MESSAGES;
    queue->count--;
}

/* ---- From the stack's thread ----
 *
 * bt_link_close() doesn't wait for ever: without buffers there is nothing to
 * do any more. */

static bool may_send(void)
{
    return buffers->out.count > 0
        && (uint8_t)(peer_link.sent - peer_link.they_read) < QUEUE_MESSAGES;
}

/* Worth a message of its own: they may soon have to wait for it */
static bool must_tell_read(void)
{
    return (uint8_t)(peer_link.read - peer_link.told_read) >= QUEUE_MESSAGES / 2;
}

static void on_up(const struct bt_link_peer *peer, bool caller)
{
    mutex_lock(&mutex);
    if (buffers)
    {
        memset(&peer_link, 0, sizeof(peer_link));
        peer_link.linked = true;
        peer_link.caller = caller;
        strlcpy(peer_link.name, peer->name, sizeof(peer_link.name));
        buffers->out.count = buffers->in.count = 0;
    }
    mutex_unlock(&mutex);
}

static void on_down(enum bt_link_end why)
{
    static const uint8_t ends[] = {
        [BT_LINK_END_LOCAL] = PLAYER_LINK_END_LOCAL,
        [BT_LINK_END_PEER] = PLAYER_LINK_END_PEER,
        [BT_LINK_END_LOST] = PLAYER_LINK_END_LOST,
        [BT_LINK_END_NO_ANSWER] = PLAYER_LINK_END_NO_ANSWER,
    };

    mutex_lock(&mutex);
    if (!peer_link.leaving)          /* else it is known: we did it */
        peer_link.end = ends[why];
    peer_link.linked = peer_link.leaving = false;
    if (buffers)
        buffers->out.count = 0;     /* `in` can still be read */
    mutex_unlock(&mutex);
}

static void on_receive(const void *data, size_t size)
{
    const uint8_t *bytes = data;
    bool more;

    if (size < COUNT_SIZE)
        return;
    mutex_lock(&mutex);
    peer_link.they_read = bytes[0];
    if (buffers && peer_link.linked && size > COUNT_SIZE
        && !queue_put(&buffers->in, bytes + COUNT_SIZE, size - COUNT_SIZE))
        peer_link.overrun = true;
    more = buffers && peer_link.linked && may_send();
    mutex_unlock(&mutex);
    if (more)
        bt_link_kick();
}

static size_t on_next(void *buf, size_t max)
{
    uint8_t *bytes = buf;
    const struct message *message;
    size_t size = 0;

    mutex_lock(&mutex);
    peer_link.handing = false;
    if (buffers && peer_link.linked && may_send())
    {
        message = queue_first(&buffers->out);
        if (message->size + (size_t)COUNT_SIZE <= max)
        {
            memcpy(bytes + COUNT_SIZE, message->data, message->size);
            size = COUNT_SIZE + message->size;
        }
        queue_drop_first(&buffers->out);
        peer_link.handing = true;
        peer_link.sent++;
    }
    else if (buffers && peer_link.linked && must_tell_read())
        size = COUNT_SIZE;
    if (size > 0)
        bytes[0] = peer_link.told_read = peer_link.read;
    mutex_unlock(&mutex);
    return size;
}

static const struct bt_link_callbacks callbacks = {
    .up = on_up, .down = on_down, .receive = on_receive, .next = on_next,
};

/* ---- The plugin's side ---- */

static void free_buffers(void)
{
    mutex_lock(&mutex);
    buffers = NULL;
    mutex_unlock(&mutex);
    core_free(buffers_handle);
    buffers_handle = 0;
}

static bool allocate_buffers(void)
{
    buffers_handle = core_alloc_top(sizeof(*buffers));
    if (buffers_handle <= 0)
        return false;
    core_pin(buffers_handle);
    buffers = core_get_data(buffers_handle);
    memset(buffers, 0, sizeof(*buffers));
    return true;
}

static void link_close(void)
{
    if (!buffers)
        return;
    bt_link_close();
    free_buffers();
}

static int link_open(const char *service, const char *name)
{
    if (!mutex_ready)
        mutex_init(&mutex);
    mutex_ready = true;
    link_close();
    if (bt_status() == BT_STATUS_OFF)
        return PLAYER_LINK_ERR_OFF;
    if (!allocate_buffers())
        return PLAYER_LINK_ERR_FAILED;
    memset(&peer_link, 0, sizeof(peer_link));
    if (bt_link_open(service, name, &callbacks))
        return PLAYER_LINK_OK;
    free_buffers();
    return bt_status() == BT_STATUS_OFF ? PLAYER_LINK_ERR_OFF
                                        : PLAYER_LINK_ERR_BUSY;
}

static enum player_link_state link_state(void)
{
    enum player_link_state state = PLAYER_LINK_CLOSED;
    bool overrun;

    if (!buffers)
        return state;
    mutex_lock(&mutex);
    if (peer_link.linked && !peer_link.leaving)
        state = PLAYER_LINK_CONNECTED;
    else if (peer_link.leaving)
        state = PLAYER_LINK_CONNECTING;     /* nothing else can start yet */
    overrun = peer_link.overrun;
    peer_link.overrun = false;
    mutex_unlock(&mutex);
    if (overrun)                /* messages are gone: so must the link be */
        bt_link_disconnect();
    if (state != PLAYER_LINK_CLOSED)
        return state;

    switch (bt_link_state())
    {
    case BT_LINK_CLOSED:        /* Bluetooth was switched off */
        return PLAYER_LINK_CLOSED;
    case BT_LINK_OPEN:
        return bt_link_searching() ? PLAYER_LINK_SEARCHING : PLAYER_LINK_IDLE;
    default:                    /* also up, but on_up() is still to come */
        return PLAYER_LINK_CONNECTING;
    }
}

static enum player_link_end link_end_reason(void) { return peer_link.end; }

static int link_search(void)
{
    if (link_state() != PLAYER_LINK_IDLE)
        return PLAYER_LINK_ERR_STATE;
    return bt_link_search(true) ? PLAYER_LINK_OK : PLAYER_LINK_ERR_FAILED;
}

static void link_search_stop(void)
{
    if (buffers)
        bt_link_search(false);
}

static int link_found(struct player_link_found *list, int max)
{
    static struct bt_link_peer peers[PLAYER_LINK_FOUND_MAX];
    int count;

    if (!buffers)
        return 0;
    count = bt_link_found(peers, MIN(max, PLAYER_LINK_FOUND_MAX));
    for (int i = 0; i < count; i++)
    {
        memset(&list[i], 0, sizeof(list[i]));
        memcpy(list[i].address.bytes, peers[i].addr.b,
               sizeof(list[i].address.bytes));
        strlcpy(list[i].name, peers[i].name, sizeof(list[i].name));
        list[i].rssi = peers[i].rssi;
        list[i].same_service = list[i].service_known = true;
    }
    return count;
}

static int link_connect(const struct player_link_address *to)
{
    enum player_link_state state = link_state();
    bt_addr_t address;

    if (state != PLAYER_LINK_IDLE && state != PLAYER_LINK_SEARCHING)
        return PLAYER_LINK_ERR_STATE;
    if (state == PLAYER_LINK_SEARCHING)
        bt_link_search(false);
    memcpy(address.b, to->bytes, sizeof(address.b));
    return bt_link_connect(&address) ? PLAYER_LINK_OK : PLAYER_LINK_ERR_FAILED;
}

static void link_disconnect(void)
{
    bool linked;

    if (!buffers)
        return;
    mutex_lock(&mutex);
    linked = peer_link.linked;
    if (linked)
    {
        peer_link.leaving = true;
        peer_link.end = PLAYER_LINK_END_LOCAL;
        buffers->out.count = buffers->in.count = 0;
    }
    mutex_unlock(&mutex);
    if (linked || bt_link_state() == BT_LINK_CALLING)
        bt_link_disconnect();
}

static bool is_linked(void)
{
    return buffers && peer_link.linked && !peer_link.leaving;
}

static int link_peers(void) { return is_linked() ? 1 : 0; }

static const char *link_peer_name(int peer)
{
    (void)peer;
    return peer_link.name;
}

static bool link_is_caller(void) { return peer_link.caller; }

static int link_message_max(void) { return TEXT_MAX; }

static int link_send(int peer, const void *data, size_t size)
{
    int result = PLAYER_LINK_OK;

    (void)peer;
    if (size == 0 || size > TEXT_MAX)
        return PLAYER_LINK_ERR_SIZE;
    if (!buffers)
        return PLAYER_LINK_ERR_STATE;
    mutex_lock(&mutex);
    if (!is_linked())
        result = PLAYER_LINK_ERR_STATE;
    else if (!queue_put(&buffers->out, data, size))
        result = PLAYER_LINK_ERR_FULL;
    mutex_unlock(&mutex);
    if (result == PLAYER_LINK_OK)
        bt_link_kick();
    return result;
}

static int link_send_waiting(int peer)
{
    int waiting;

    (void)peer;
    if (!is_linked())
        return 0;
    /* In the order in which a message moves on, so as not to miss it */
    mutex_lock(&mutex);
    waiting = buffers->out.count + peer_link.handing;
    mutex_unlock(&mutex);
    return waiting + bt_link_in_flight();
}

static int link_receive(int *peer, void *data, size_t max)
{
    const struct message *message;
    bool tell = false;
    int size = 0;

    if (!buffers)
        return 0;
    mutex_lock(&mutex);
    message = queue_first(&buffers->in);
    if (message)
    {
        size = message->size <= max ? message->size : PLAYER_LINK_ERR_SIZE;
        if (size > 0)
            memcpy(data, message->data, size);
        queue_drop_first(&buffers->in);
        peer_link.read++;
        tell = peer_link.linked && must_tell_read();
    }
    mutex_unlock(&mutex);
    if (tell)
        bt_link_kick();
    if (size != 0 && peer)
        *peer = 0;
    return size;
}

const struct player_link_api player_link = {
    .version = PLAYER_LINK_VERSION,
    .open = link_open, .close = link_close,
    .state = link_state, .end_reason = link_end_reason,
    .search = link_search, .search_stop = link_search_stop,
    .found = link_found,
    .connect = link_connect, .disconnect = link_disconnect,
    .peers = link_peers, .peer_name = link_peer_name,
    .is_caller = link_is_caller,
    .message_max = link_message_max, .send = link_send,
    .send_waiting = link_send_waiting, .receive = link_receive,
};
