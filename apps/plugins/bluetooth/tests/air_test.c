/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What comes from the air into firmware/bluetooth/link.c and from there into
 * firmware/player-link-bt.c, whole and too long: the test is the L2CAP below
 * them. And callbacks that come after the link was closed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bt_stack_stub.h"
#include "../../../../firmware/bluetooth/link.c"
#undef link_open       /* bt.h's, not for the next file */
#include "../../../../firmware/player-link-bt.c"

#define CHECK(what) do { if (!(what)) { \
    printf("FAILED line %d: %s\n", __LINE__, #what); exit(1); } } while (0)

#define OWN_HEADERS (LINK_HDR + COUNT_SIZE)

static struct bt_state state;
static struct l2cap_chan channel;
static int hung_up;

struct bt_state *bt = &state;

/* ---- The stack around link.c ---- */

void hci_disconnect(void) { hung_up++; }
void hci_announce(void) { }
void hci_scan(bool start) { (void)start; }
void hci_connect(const bt_addr_t *addr) { (void)addr; }
void bt_timer(int which, long ticks) { (void)which; (void)ticks; }
bool bt_scan(bool start) { (void)start; return true; }
bool bt_scanning(void) { return false; }
enum bt_status bt_status(void) { return BT_STATUS_ON; }
struct l2cap_chan *l2cap_open(uint16_t psm) { (void)psm; return &channel; }
static size_t last_sent;
void l2cap_send(struct l2cap_chan *c, size_t len)
{
    (void)c;
    CHECK(BT_HDR + len <= sizeof(state.tx));
    last_sent = len;
}
uint32_t crc_32(const void *src, uint32_t len, uint32_t crc)
{
    const uint8_t *bytes = src;
    while (len--)
        crc = crc * 31 + *bytes++;
    return crc;
}
void queue_post(struct event_queue *queue, long id, intptr_t data)
{
    (void)queue; (void)data;
    if (id == BT_MSG_LINK_OPEN || id == BT_MSG_LINK_HANG_UP)
        link_message(id);           /* the thread; it never closes in time */
}
void semaphore_init(struct semaphore *s, int max, int start)
{
    (void)s; (void)max; (void)start;
}
int semaphore_wait(struct semaphore *s, int timeout)
{
    (void)s; (void)timeout;
    return -1;
}

/* ---- The other player ---- */

/* From memory of just that size, so that reading past it shows too */
static void from_air(size_t size)
{
    uint8_t *data = calloc(1, size + !size);

    if (size > OWN_HEADERS)
        memset(data + OWN_HEADERS, 0x5a, size - OWN_HEADERS);
    link_event(&channel, CHAN_DATA, data, size);
    free(data);
}

static void link_up(void)
{
    static const uint8_t hello_data[] = { HELLO_VERSION, 'y', 'o', 'u' };

    memset(&state, 0, sizeof(state));
    state.up = true;
    CHECK(player_link.open("games", "me") == PLAYER_LINK_OK);
    state.link.state = LINK_UP;
    link_start();
    link_event(&channel, CHAN_OPEN, NULL, 0);
    link_event(&channel, CHAN_DATA, hello_data, sizeof(hello_data));
    CHECK(player_link.state() == PLAYER_LINK_CONNECTED);
    CHECK(strcmp(player_link.peer_name(0), "you") == 0);
    hung_up = 0;
}

static int take(void)
{
    uint8_t data[PLAYER_LINK_MESSAGE_MAX];
    int size = player_link.receive(NULL, data, sizeof(data));

    for (int i = 0; i < size; i++)
        CHECK(data[i] == 0x5a);
    return size;
}

static void close_link(void)
{
    player_link.close();
    CHECK(player_link.state() == PLAYER_LINK_CLOSED);
}

/* ---- Tests ---- */

static void sizes_up_to_the_limit(void)
{
    link_up();
    for (size_t size = 0; size <= LINK_HDR + BT_LINK_MESSAGE_MAX; size++)
    {
        int text = size > OWN_HEADERS ? (int)(size - OWN_HEADERS) : 0;
        from_air(size);
        CHECK(take() == text);
        CHECK(take() == 0);
    }
    CHECK(TEXT_MAX == player_link.message_max());
    CHECK(hung_up == 0);
    close_link();
}

/* Each of the queue's places: the last one ends the block */
static void full_queue_at_the_limit(void)
{
    link_up();
    for (int i = 0; i < QUEUE_MESSAGES; i++)
        from_air(LINK_HDR + BT_LINK_MESSAGE_MAX);
    for (int i = 0; i < QUEUE_MESSAGES; i++)
        CHECK(take() == TEXT_MAX);
    CHECK(take() == 0 && hung_up == 0);
    close_link();
}

/* The other way: the thread's buffer holds the longest with its headers */
static void sends_the_longest(void)
{
    static uint8_t data[TEXT_MAX];

    link_up();
    state.acl_total = state.acl_credits = 1;
    channel.rmtu = BT_MTU;
    CHECK(player_link.send(0, data, sizeof(data) + 1) == PLAYER_LINK_ERR_SIZE);
    CHECK(player_link.send(0, data, sizeof(data)) == PLAYER_LINK_OK);
    link_pump();
    CHECK(last_sent == LINK_HDR + BT_LINK_MESSAGE_MAX);
    close_link();
}

/* link.c ends the link, and passes nothing on */
static void too_long(void)
{
    for (size_t size = LINK_HDR + BT_LINK_MESSAGE_MAX + 1; size <= BT_MTU;
         size++)
    {
        link_up();
        for (int i = 0; i < QUEUE_MESSAGES; i++)
            from_air(size);
        CHECK(hung_up == QUEUE_MESSAGES && take() == 0);
        link_gone();
        CHECK(player_link.end_reason() == PLAYER_LINK_END_LOST);
        close_link();
    }
}

/* The same for player-link-bt.c by itself */
static void too_long_for_a_place(void)
{
    uint8_t *data = calloc(1, BT_MTU);

    for (size_t size = BT_LINK_MESSAGE_MAX + 1; size <= BT_MTU; size++)
    {
        link_up();
        for (int i = 0; i < QUEUE_MESSAGES; i++)
            callbacks.receive(data, size);
        CHECK(take() == 0);
        player_link.state();            /* it sees that a message is lost */
        CHECK(hung_up == 1);
        close_link();
    }
    free(data);
}

static void callbacks_after_closing(void)
{
    static const struct bt_link_peer peer = { .name = "late" };
    uint8_t data[BT_LINK_MESSAGE_MAX] = { 0 };

    for (int linked = 0; linked < 2; linked++)
    {
        link_up();
        if (!linked)
            callbacks.down(BT_LINK_END_PEER);
        close_link();
        callbacks.receive(data, sizeof(data));
        CHECK(callbacks.next(data, sizeof(data)) == 0);
        callbacks.down(BT_LINK_END_LOST);
        callbacks.up(&peer, true);
        callbacks.receive(data, sizeof(data));
        CHECK(callbacks.next(data, sizeof(data)) == 0);
        callbacks.down(BT_LINK_END_LOST);
        CHECK(player_link.state() == PLAYER_LINK_CLOSED);
        CHECK(player_link.peers() == 0 && take() == 0);
    }
}

int main(void)
{
    static const struct { const char *what; void (*test)(void); } tests[] = {
        { "messages of every size up to the limit", sizes_up_to_the_limit },
        { "a full queue of the longest", full_queue_at_the_limit },
        { "sending the longest", sends_the_longest },
        { "longer ones end the link", too_long },
        { "...also when they get past it", too_long_for_a_place },
        { "callbacks after closing", callbacks_after_closing },
    };

    setvbuf(stdout, NULL, _IONBF, 0);
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
    {
        tests[i].test();
        printf("ok     %s\n", tests[i].what);
    }
    return 0;
}
