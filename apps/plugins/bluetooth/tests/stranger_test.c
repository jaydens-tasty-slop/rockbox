/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Devices that page the player, to firmware/bluetooth's hci.c, l2cap.c and
 * hid.c: one it doesn't know may not pair, one that it has a key for is let
 * in, and one that the user connects to pairs. And one that takes no answers
 * doesn't hold the thread up. The test is the controller and the layers
 * above. */
#include <stdlib.h>
#include "bt.h"

#define CHECK(what) do { if (!(what)) { \
    printf("FAILED line %d: %s\n", __LINE__, #what); exit(1); } } while (0)

enum
{
    EV_CONNECTED = 0x03, EV_REQUEST = 0x04, EV_GONE = 0x05, EV_AUTH = 0x06,
    EV_ENCRYPTED = 0x08, EV_PIN = 0x16, EV_KEY_REQUEST = 0x17,
    EV_KEY = 0x18, EV_IO_CAP = 0x31,
    CMD_CONNECT = 0x0405, CMD_DISCONNECT = 0x0406, CMD_KEY = 0x040b,
    CMD_NO_KEY = 0x040c, CMD_PIN = 0x040d, CMD_NO_PIN = 0x040e,
    CMD_AUTHENTICATE = 0x0411, CMD_IO_CAP = 0x042b, CMD_NO_IO_CAP = 0x0434,
    COD_HEADSET = 0x240404, COD_GAMEPAD = 0x002508,
    KEY_MISSING = 0x06, AUTH_FAILED = 0x05, LOCAL_HANG_UP = 0x16,
};

static struct bt_state state;
struct bt_state *bt = &state;
long current_tick;
static uint16_t commands[256];
static int command_count, packet_count;
static int frees_after;             /* at this wait from now a buffer is free */
static const uint8_t them[6] = { 6, 5, 4, 3, 2, 1 };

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

    (void)size;
    if (p[0] == BT_H4_CMD)
    {
        CHECK(command_count < 256);
        commands[command_count++] = p[1] | p[2] << 8;
        bt->cmd_credits = 1;
    }
    else
        packet_count++;
    return true;
}
/* The controller reports a sent packet */
static void one_is_free(void)
{
    static const uint8_t completed[] = { BT_H4_EVT, 0x13, 5, 1, 1, 0, 1, 0 };

    CHECK(hci_rx_flow(completed, sizeof(completed)));
}

int semaphore_wait(struct semaphore *s, int timeout)
{
    (void)s;
    if (frees_after && !--frees_after)
    {
        current_tick++;
        one_is_free();
        return 0;   /* OBJ_WAIT_SUCCEEDED */
    }
    current_tick += timeout;
    return OBJ_WAIT_TIMEDOUT;
}
void semaphore_release(struct semaphore *s) { (void)s; }
void sleep_ticks(int ticks) { current_tick += ticks; }
void queue_post(struct event_queue *queue, long id, intptr_t data)
{
    (void)queue; (void)id; (void)data;
}
void bt_init_done(bool ok) { (void)ok; }
void bt_restart(void) { }
void bt_timer(int which, long ticks) { (void)which; (void)ticks; }
void bt_update_status(void) { }
void bt_name_learned(const bt_addr_t *addr, const char *name, size_t max)
{
    (void)addr; (void)name; (void)max;
}
const char *bt_name_of(const bt_addr_t *addr) { (void)addr; return NULL; }
struct bt_key *bt_key_find(const bt_addr_t *addr)
{
    return bt->nkeys && !memcmp(&bt->keys[0].addr, addr, sizeof(*addr))
           ? &bt->keys[0] : NULL;
}
void bt_key_store(const bt_addr_t *addr, const uint8_t *key, uint8_t type)
{
    (void)type;
    bt->nkeys = 1;
    bt->keys[0].addr = *addr;
    bt->keys[0].cod = bt->link.cod;
    memcpy(bt->keys[0].key, key, LINK_KEY_LEN);
}
void bt_key_used(const bt_addr_t *addr) { (void)addr; }
void bt_key_forget(const bt_addr_t *addr) { (void)addr; bt->nkeys = 0; }
#define LAYER(name) void name(struct l2cap_chan *c, int event, \
                              const uint8_t *p, size_t size) \
    { (void)c; (void)event; (void)p; (void)size; }
LAYER(avdtp_event)
LAYER(avrcp_event)
LAYER(sdp_event)
LAYER(rfcomm_event)
bool avdtp_accept(void) { return true; }
void avdtp_link_secured(void) { }
void hfp_link_up(void) { }
uint32_t crc_32r(const void *data, uint32_t size, uint32_t crc)
{
    (void)data; (void)size;
    return crc;
}
void panicf(const char *format, ...) { puts(format); abort(); }

/* ---- The controller and the device ---- */

static void event(uint8_t code, const void *data, int size)
{
    uint8_t packet[64] = { code, size };

    memcpy(packet + 2, data, size);
    hci_event(packet, 2 + size);
}

static void from_them(uint16_t channel, const void *data, int size)
{
    uint8_t packet[1100];

    put_le16(packet, 1 | 0x2000);       /* the handle; a first fragment */
    put_le16(packet + 2, size + 4);
    put_le16(packet + 4, size);
    put_le16(packet + 6, channel);
    memcpy(packet + 8, data, size);
    hci_acl(packet, 8 + size);
}

static bool commanded(uint16_t command)
{
    for (int i = 0; i < command_count; i++)
        if (commands[i] == command)
            return true;
    return false;
}

static void fresh_player(void)
{
    memset(&state, 0, sizeof(state));
    state.up = true;
    state.cmd_credits = 1;
    state.acl_total = state.acl_credits = 100;
    state.acl_mtu = 1021;
    command_count = packet_count = 0;
}

static void have_key(uint32_t class)
{
    bt->nkeys = 1;
    memcpy(&bt->keys[0].addr, them, sizeof(them));
    bt->keys[0].cod = class;
}

static void link_made(void)
{
    uint8_t made[11] = { 0, 1, 0 };

    memcpy(made + 3, them, sizeof(them));
    made[9] = 1;
    event(EV_CONNECTED, made, sizeof(made));
    CHECK(bt->link.state == LINK_UP);
    command_count = 0;
}

static void they_page(uint32_t class)
{
    uint8_t request[10] = { 0 };

    memcpy(request, them, sizeof(them));
    request[6] = class;
    request[7] = class >> 8;
    request[8] = class >> 16;
    request[9] = 1;
    event(EV_REQUEST, request, sizeof(request));
    link_made();
    CHECK(!(bt->link.flags & LF_OUTGOING));
}

static void we_page(void)
{
    bt_addr_t addr;

    memcpy(&addr, them, sizeof(addr));
    hci_connect(&addr);
    CHECK(commanded(CMD_CONNECT));
    link_made();
    CHECK(bt->link.flags & LF_OUTGOING);
}

static uint16_t they_open(uint16_t psm, uint16_t their_channel)
{
    uint8_t request[8] = { 2, 9, 4, 0 };

    put_le16(request + 4, psm);
    put_le16(request + 6, their_channel);
    from_them(1, request, sizeof(request));
    for (int i = 0; i < BT_CHANNELS; i++)
        if (bt->chan[i].lcid && bt->chan[i].rcid == their_channel)
            return bt->chan[i].lcid;
    return 0;
}

static void authenticated(uint8_t status)
{
    const uint8_t done[3] = { status, 1, 0 };
    event(EV_AUTH, done, sizeof(done));
}

static void encrypted(void)
{
    static const uint8_t on[4] = { 0, 1, 0, 1 };
    event(EV_ENCRYPTED, on, sizeof(on));
}

static void new_key(void)
{
    uint8_t key[23];

    memset(key, 0xaa, sizeof(key));
    memcpy(key, them, sizeof(them));
    key[22] = 4;
    event(EV_KEY, key, sizeof(key));
}

/* ---- Tests ---- */

static void stranger_may_not_pair(void)
{
    static const uint32_t classes[] = { COD_HEADSET, COD_GAMEPAD, 0 };

    for (int old = 0; old < 2; old++)
        for (size_t i = 0; i < ARRAYLEN(classes); i++)
        {
            fresh_player();
            they_page(classes[i]);
            they_open(PSM_AVDTP, 0x50);
            CHECK(commanded(CMD_AUTHENTICATE));
            event(EV_KEY_REQUEST, them, sizeof(them));
            CHECK(commanded(CMD_NO_KEY));
            event(old ? EV_PIN : EV_IO_CAP, them, sizeof(them));
            CHECK(commanded(old ? CMD_NO_PIN : CMD_NO_IO_CAP));
            CHECK(!commanded(CMD_PIN) && !commanded(CMD_IO_CAP));
            authenticated(AUTH_FAILED);
            CHECK(bt->nkeys == 0 && !(bt->link.flags & LF_ENCRYPT));
            CHECK(!hid_accept(PSM_HID_CTRL));
        }
}

static void paired_one_is_let_in(void)
{
    fresh_player();
    have_key(COD_GAMEPAD);
    they_page(COD_GAMEPAD);
    CHECK(hid_accept(PSM_HID_CTRL));
    CHECK(they_open(PSM_HID_CTRL, 0x50) != 0);
    event(EV_KEY_REQUEST, them, sizeof(them));
    CHECK(commanded(CMD_KEY) && !commanded(CMD_NO_KEY));
    authenticated(0);
    encrypted();
    CHECK((bt->link.flags & LF_ENCRYPT) && bt->nkeys == 1);
    CHECK(!commanded(CMD_DISCONNECT));
}

/* Someone else with that device's address, or it has lost its key: the
 * pairing stays until the user connects to it */
static void their_lost_key_costs_us_nothing(void)
{
    fresh_player();
    have_key(COD_HEADSET);
    they_page(COD_HEADSET);
    they_open(PSM_AVDTP, 0x50);
    event(EV_KEY_REQUEST, them, sizeof(them));
    authenticated(KEY_MISSING);
    CHECK(bt->nkeys == 1);
    event(EV_IO_CAP, them, sizeof(them));
    CHECK(!commanded(CMD_IO_CAP));
}

static void the_users_choice_pairs(void)
{
    for (int lost = 0; lost < 2; lost++)    /* it has forgotten our key */
    {
        fresh_player();
        if (lost)
            have_key(COD_HEADSET);
        we_page();
        hci_secure();
        event(EV_KEY_REQUEST, them, sizeof(them));
        if (lost)
        {
            authenticated(KEY_MISSING);
            CHECK(bt->nkeys == 0);
            event(EV_KEY_REQUEST, them, sizeof(them));
        }
        CHECK(commanded(CMD_NO_KEY));
        event(EV_IO_CAP, them, sizeof(them));
        CHECK(commanded(CMD_IO_CAP) && !commanded(CMD_NO_IO_CAP));
        event(EV_PIN, them, sizeof(them));
        CHECK(commanded(CMD_PIN) && !commanded(CMD_NO_PIN));
        new_key();
        authenticated(0);
        encrypted();
        CHECK(bt->nkeys == 1 && (bt->link.flags & LF_ENCRYPT));
    }
}

/* It calls us just as the user picks it, as a gamepad or a headset may that
 * has lost its key or never had one: that link ends, ours pairs */
static void picked_while_it_calls(void)
{
    static const uint32_t classes[] = { COD_HEADSET, COD_GAMEPAD };

    for (size_t i = 0; i < ARRAYLEN(classes); i++)
    {
        static const uint8_t gone[4] = { 0, 1, 0, LOCAL_HANG_UP };
        bt_addr_t addr;

        memcpy(&addr, them, sizeof(addr));
        fresh_player();
        they_page(classes[i]);
        hci_connect(&addr);
        CHECK(commanded(CMD_DISCONNECT) && !commanded(CMD_CONNECT));
        event(EV_GONE, gone, sizeof(gone));
        CHECK(commanded(CMD_CONNECT));
        link_made();
        CHECK(bt->link.flags & LF_OUTGOING);
        hci_secure();
        event(EV_IO_CAP, them, sizeof(them));
        CHECK(commanded(CMD_IO_CAP) && !commanded(CMD_NO_IO_CAP));
        new_key();
        authenticated(0);
        encrypted();
        CHECK(bt->nkeys == 1 && (bt->link.flags & LF_ENCRYPT));
        CHECK(classes[i] != COD_GAMEPAD || hid_accept(PSM_HID_CTRL));
    }

    /* one that has its key keeps the link that it made */
    fresh_player();
    have_key(COD_GAMEPAD);
    they_page(COD_GAMEPAD);
    hci_connect((const bt_addr_t *)them);
    CHECK(!commanded(CMD_DISCONNECT) && bt->link.state == LINK_UP);
}

/* Many questions in one packet, and no answer is ever taken */
static void takes_no_answers(void)
{
    uint8_t questions[672];
    long before;

    fresh_player();
    bt->acl_total = bt->acl_credits = 8;
    they_page(COD_HEADSET);
    for (int i = 0; i < 672; i += 4)
        memcpy(questions + i, (const uint8_t[]){ 8, 1, 0, 0 }, 4);
    before = current_tick;
    from_them(1, questions, sizeof(questions));
    CHECK(packet_count == 8);
    CHECK(current_tick - before <= 3 * HZ);

    /* then it takes them again */
    before = current_tick;
    bt->acl_credits = 8;
    from_them(1, questions, 4);
    CHECK(packet_count == 9 && !bt->link.waited && current_tick == before);
}

/* One that takes nothing but asks ten times a second: the waits for its
 * answers leave the thread most of its time */
static void asks_on_and_on(void)
{
    static const uint8_t question[] = { 8, 1, 0, 0 };
    long waited = 0;

    fresh_player();
    bt->acl_total = bt->acl_credits = 8;
    they_page(COD_HEADSET);
    bt->acl_credits = 0;
    for (int i = 0; i < 100; i++)
    {
        long before = current_tick;

        from_them(1, question, 4);
        waited += current_tick - before;
        current_tick += HZ / 10;
    }
    CHECK(packet_count == 0 && waited <= 4 * HZ);
}

/* The link is back after a silence that cost an answer: the next one waits
 * for a buffer as ever, whether one is reported free before or after the
 * question that it answers */
static void answers_after_a_silence(void)
{
    static const uint8_t question[] = { 8, 1, 0, 0 };

    for (int first = 0; first < 2; first++)
    {
        fresh_player();
        bt->acl_total = bt->acl_credits = 8;
        they_page(COD_HEADSET);
        bt->acl_credits = 0;                    /* full of music */
        from_them(1, question, 4);
        CHECK(packet_count == 0 && bt->acl_credits == 0);

        if (first)
        {
            one_is_free();
            bt->acl_credits = 0;                /* music took it */
        }
        frees_after = 1;
        from_them(1, question, 4);
        CHECK(packet_count == 1);
    }
}

int main(void)
{
    static const struct { const char *what; void (*test)(void); } tests[] = {
        { "a stranger that pages us may not pair", stranger_may_not_pair },
        { "a paired one that pages us is let in", paired_one_is_let_in },
        { "one without its key doesn't cost us ours",
          their_lost_key_costs_us_nothing },
        { "one that we page pairs", the_users_choice_pairs },
        { "...also when it calls at that moment", picked_while_it_calls },
        { "one that takes no answers holds up nothing", takes_no_answers },
        { "...nor when it asks on and on", asks_on_and_on },
        { "one that was away for a while gets its answer",
          answers_after_a_silence },
    };

    setvbuf(stdout, NULL, _IONBF, 0);
    for (size_t i = 0; i < ARRAYLEN(tests); i++)
    {
        tests[i].test();
        printf("ok     %s\n", tests[i].what);
    }
    return 0;
}
