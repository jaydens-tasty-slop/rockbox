/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How often the player calls a device that isn't there, and starts a stream
 * that the headset stopped: firmware/bluetooth's hci.c, avdtp.c and hid.c
 * with their timers, in a release build's form (logf() is nothing). The test
 * is the controller, L2CAP and the headset. */
#include <stdlib.h>
#include "bt.h"

#define CHECK(what) do { if (!(what)) { \
    printf("FAILED line %d: %s\n", __LINE__, #what); exit(1); } } while (0)

enum
{
    CMD_CONNECT = 0x0405, CMD_CANCEL = 0x0408, CMD_DISCONNECT = 0x0406,
    EV_CONNECTED = 0x03, EV_GONE = 0x05,
    NO_ANSWER = 0x04, TIMED_OUT = 0x08,
    AVDTP_START = 7, AVDTP_SUSPEND = 9, ACCEPT = 2, REJECT = 3,
    MINUTE = 60 * HZ, HOUR = 60 * MINUTE, PAGE_TICKS = 512,
};

static struct bt_state state;
struct bt_state *bt = &state;
long current_tick;
static const bt_addr_t first = {{ 1, 2, 3, 4, 5, 6 }};
static const bt_addr_t second = {{ 2, 2, 3, 4, 5, 6 }};
static bt_addr_t paged;         /* the last one called */
static long page_ends;          /* 0: no page runs */
static int pages, hang_ups, starts;
static bool refuses;            /* the headset, each START */
static uint8_t start_label;

/* ---- What the three files call ---- */

size_t strlcpy(char *to, const char *from, size_t size)
{
    snprintf(to, size, "%s", from);
    return strlen(from);
}
bool bt_drv_open(bt_drv_recv_fn receive) { (void)receive; return true; }
void bt_drv_close(void) { }
bool bt_drv_send(const void *packet, size_t size)
{
    const uint8_t *p = packet;
    int command = p[1] | p[2] << 8;

    (void)size;
    if (p[0] != BT_H4_CMD)
        return true;
    bt->cmd_credits = 1;
    if (command == CMD_CONNECT)
    {
        pages++;
        memcpy(&paged, p + 4, sizeof(paged));
        page_ends = current_tick + PAGE_TICKS;
    }
    else if (command == CMD_CANCEL)
        page_ends = current_tick + 1;
    else if (command == CMD_DISCONNECT)
        hang_ups++;
    return true;
}
int semaphore_wait(struct semaphore *s, int timeout)
{
    (void)s;
    current_tick += timeout;
    return OBJ_WAIT_TIMEDOUT;
}
void semaphore_release(struct semaphore *s) { (void)s; }
void sleep_ticks(int ticks) { current_tick += ticks; }
void queue_post(struct event_queue *queue, long id, intptr_t data)
{
    (void)queue; (void)id; (void)data;
}
bool button_queue_empty(void) { return true; }
void button_queue_post(long id, intptr_t data) { (void)id; (void)data; }
void bt_init_done(bool ok) { (void)ok; }
void bt_restart(void) { }
void bt_timer(int which, long ticks)
{
    bt->timers[which] = ticks ? current_tick + ticks : 0;
}
void bt_update_status(void) { }
void bt_name_learned(const bt_addr_t *addr, const char *name, size_t max)
{
    (void)addr; (void)name; (void)max;
}
const char *bt_name_of(const bt_addr_t *addr) { (void)addr; return NULL; }
struct bt_key *bt_key_find(const bt_addr_t *addr) { (void)addr; return NULL; }
void bt_key_store(const bt_addr_t *addr, const uint8_t *key, uint8_t type)
{
    (void)addr; (void)key; (void)type;
}
void bt_key_used(const bt_addr_t *addr) { (void)addr; }
void bt_key_forget(const bt_addr_t *addr) { (void)addr; }
void l2cap_link_up(void) { }
void l2cap_link_down(void) { }
void l2cap_link_secured(bool ok) { (void)ok; }
void l2cap_rx(const uint8_t *p, size_t size) { (void)p; (void)size; }
struct l2cap_chan *l2cap_open(uint16_t psm) { (void)psm; return NULL; }
void l2cap_close(struct l2cap_chan *c) { (void)c; }
void l2cap_send(struct l2cap_chan *c, size_t size)
{
    const uint8_t *p = bt->tx + BT_HDR;

    (void)c; (void)size;
    if ((p[0] & 3) == 0 && p[1] == AVDTP_START)
    {
        starts++;
        start_label = p[0] >> 4;
    }
}
void avrcp_volume(void) { }
void hfp_stream_opened(void) { }
bool media_open(void) { return true; }
void media_close(void) { }
void media_start(void) { }
void media_stop(void) { }
uint32_t crc_32r(const void *data, uint32_t size, uint32_t crc)
{
    (void)data; (void)size;
    return crc;
}

/* ---- The controller and the headset ---- */

static void connected(uint8_t status)
{
    uint8_t packet[13] = { EV_CONNECTED, 11, status, 1, 0 };

    memcpy(packet + 5, &bt->link.addr, sizeof(bt_addr_t));
    packet[11] = 1;
    hci_event(packet, sizeof(packet));
}

static void link_gone_for(uint8_t reason)
{
    const uint8_t packet[6] = { EV_GONE, 4, 0, 1, 0, reason };
    hci_event(packet, sizeof(packet));
}

static void from_headset(uint8_t type, uint8_t label, uint8_t signal,
                         uint8_t last)
{
    const uint8_t packet[4] = { label << 4 | type, signal, 1 << 2, last };
    avdtp_event(bt->av.sig, CHAN_DATA, packet,
                type == ACCEPT ? 2 : type == REJECT ? 4 : 3);
}

static bool due(int timer)
{
    if (!bt->timers[timer] || current_tick < bt->timers[timer])
        return false;
    bt->timers[timer] = 0;
    return true;
}

static void pass(long ticks)
{
    for (long end = current_tick + ticks; current_tick < end; current_tick++)
    {
        if (page_ends && current_tick >= page_ends)
        {
            page_ends = 0;
            connected(NO_ANSWER);
        }
        if (due(T_REPAGE))
            hci_repage_timer();
        if (due(T_HID))
            hid_timer();
        if (due(T_AVDTP))
        {
            avdtp_timer(T_AVDTP);
            if (bt->av.pending == AVDTP_START)
                from_headset(refuses ? REJECT : ACCEPT, start_label,
                             AVDTP_START, 0x31);
        }
    }
}

static void fresh_player(void)
{
    memset(&state, 0, sizeof(state));
    state.up = true;
    state.cmd_credits = 1;
    state.acl_total = state.acl_credits = 8;
    state.acl_mtu = 1021;
    current_tick = 1;
    page_ends = pages = hang_ups = starts = 0;
    refuses = false;
}

static struct l2cap_chan *playing(void)
{
    static struct l2cap_chan signalling;

    fresh_player();
    signalling = (struct l2cap_chan){ .state = CH_OPEN, .lcid = 0x40 };
    bt->link.state = LINK_UP;
    bt->av.sig = &signalling;
    bt->av.state = ST_STREAMING;
    bt->av.want = true;
    return &signalling;
}

/* ---- Tests ---- */

static void absent_headset(void)
{
    fresh_player();
    hci_connect(&first);
    pass(HOUR);
    CHECK(pages == 4);

    /* lost with its stream: for about five minutes */
    playing();
    bt->link.addr = first;
    bt->link.handle = 1;
    bt->av.announced = true;
    link_gone_for(TIMED_OUT);
    pass(HOUR);
    CHECK(pages > 10 && pages <= 20);
}

static void the_user_stops_it(void)
{
    static const long when[] = { 2 * HZ, 8 * HZ, 12 * HZ };

    /* during the first page, between two, during the second */
    for (size_t i = 0; i < ARRAYLEN(when); i++)
    {
        int before;

        fresh_player();
        hci_user_connect(&first);
        pass(when[i]);
        before = pages;
        hci_user_disconnect();
        pass(HOUR);
        CHECK(pages == before && bt->link.state == LINK_NONE);

        hci_user_connect(&first);       /* and it can be called again */
        pass(HOUR);
        CHECK(pages == before + 4);
    }
}

static void the_user_chooses_another(void)
{
    fresh_player();
    hci_user_connect(&first);
    pass(2 * HZ);
    hci_user_connect(&second);
    pass(HOUR);
    CHECK(pages == 1 + 4 && !memcmp(&paged, &second, sizeof(paged)));
}

static void headset_suspends(void)
{
    playing();
    for (int i = 0; i < 10; i++)        /* now and then */
    {
        from_headset(0, 1, AVDTP_SUSPEND, 0);
        CHECK(bt->av.state == ST_OPEN);
        pass(10 * MINUTE);
        CHECK(bt->av.state == ST_STREAMING && starts == i + 1);
    }

    playing();
    for (int i = 0; i < 10; i++)        /* at once, each time */
    {
        if (bt->av.state == ST_STREAMING)
            from_headset(0, 1, AVDTP_SUSPEND, 0);
        pass(5 * HZ);
    }
    CHECK(starts == 3);
}

static void headset_refuses(void)
{
    playing();
    refuses = true;
    from_headset(0, 1, AVDTP_SUSPEND, 0);
    pass(15 * HZ);
    CHECK(starts == 2 && bt->av.state == ST_OPEN);
    refuses = false;                    /* the call is over */
    pass(15 * HZ);
    CHECK(starts == 3 && bt->av.state == ST_STREAMING);

    playing();
    refuses = true;
    from_headset(0, 1, AVDTP_SUSPEND, 0);
    pass(HOUR);
    CHECK(starts == 3);

    playing();                          /* paused while it is refused */
    refuses = true;
    from_headset(0, 1, AVDTP_SUSPEND, 0);
    pass(5 * HZ);
    bt->av.want = false;
    pass(HOUR);
    CHECK(starts == 1 && bt->av.state == ST_OPEN && !bt->av.pending);
}

static void gamepad_leaves_no_timer(void)
{
    fresh_player();
    hci_connect(&first);
    page_ends = 0;
    connected(0);
    CHECK(bt->link.state == LINK_UP);
    hid_link_secured();
    pass(2 * HZ);
    link_gone_for(0x13);
    hci_user_connect(&second);
    page_ends = 0;
    connected(0);
    CHECK(bt->link.state == LINK_UP);
    pass(MINUTE);
    CHECK(hang_ups == 0 && bt->link.state == LINK_UP);
}

int main(void)
{
    static const struct { const char *what; void (*test)(void); } tests[] = {
        { "a device that isn't there is called a few times", absent_headset },
        { "...and no more when the user disconnects", the_user_stops_it },
        { "...or chooses another", the_user_chooses_another },
        { "a stream that the headset suspends", headset_suspends },
        { "...or refuses to start again", headset_refuses },
        { "a gamepad's timer spares the next device",
          gamepad_leaves_no_timer },
    };

    setvbuf(stdout, NULL, _IONBF, 0);
    for (size_t i = 0; i < ARRAYLEN(tests); i++)
    {
        tests[i].test();
        printf("ok     %s\n", tests[i].what);
    }
    return 0;
}
