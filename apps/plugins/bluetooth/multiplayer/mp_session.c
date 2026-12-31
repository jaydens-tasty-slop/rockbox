/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifdef MP_NATIVE_TEST
#include <string.h>
#else
#include "plugin.h"
#define memcpy rb->memcpy
#define memset rb->memset
#endif
#include "mp_session.h"

#define PROTOCOL            1
#define KEPT_MAX            8
/* Between searches, when others can find us; varied so that two players
 * don't stay in step */
#define SEARCH_PAUSE_MS     1500
#define SEARCH_PAUSE_VARY   3000
#define GREETING_MS         5000
#define PING_MS             1000
#define SILENCE_MS          6000    /* then the link counts as broken */
#define AWAY_MS             120000  /* the same after mp_away() */
#define NOT_POLLED_MS       1000    /* then the silence was our own */
#define REDIAL_MS           1000
#ifndef GIVE_UP_MS              /* the tests are less patient */
#define GIVE_UP_MS          45000
#endif

/* Every packet: type, number, acknowledged (2 bytes each, low first), then
 * what the type says. `number` counts the kept messages, for others it is 0.
 * `acknowledged` is how many kept messages of the other side have come. */
#define PACKET_HEADER       5

enum packet_type
{
    PACKET_HELLO = 1,       /* protocol, version, 4 bytes match number */
    PACKET_OPTIONS,         /* MP_OPTIONS_MAX bytes */
    PACKET_KEPT,            /* a game's message, or a start: see below */
    PACKET_LATEST,          /* a game's message */
    PACKET_PING,            /* 4 bytes that come back in the... */
    PACKET_PONG,
    PACKET_ACKNOWLEDGE,     /* nothing: the header says it */
    PACKET_LEAVE,
    PACKET_AWAY,            /* nothing: silent until the next packet */
};

/* The first byte in a PACKET_KEPT */
enum kept_type { KEPT_GAME, KEPT_START };

struct kept
{
    uint16_t number;
    int size;               /* of data */
    uint8_t data[1 + MP_MESSAGE_MAX];
};

static const struct player_link_api *radio;
static long (*clock_ms)(void);
static struct
{
    enum mp_state state;
    enum mp_problem problem;
    int version;
    bool host;
    char opponent[PLAYER_LINK_NAME_MAX];
    struct player_link_address address;     /* whom we called */

    bool search;
    long search_again;
    int found_before;
    bool was_searching;

    bool linked;                /* there is a link, and mp_poll() knows */
    bool greeted;               /* its hello has been checked */
    long greeting_until;
    bool started;               /* a match runs or ran with this player */
    uint32_t match;             /* names the pair's time together */
    uint32_t seed;
    uint8_t options[MP_OPTIONS_MAX];

    bool away;                  /* the other one, see mp_away() */
    long polled;
    long heard, ping_at, redial_at, give_up_at;
    int round_trip;
    int delay_count, delay_shortest, delay_longest;
    long delay_sum;
} session;

static struct kept kept[KEPT_MAX];      /* sent, not acknowledged */
static int kept_first, kept_count;
static int kept_sent;                   /* of them, given to this link */
static uint16_t next_number, received_number;
static uint16_t told_number;            /* the last we acknowledged */

static uint8_t packet[PLAYER_LINK_MESSAGE_MAX];
static const uint8_t *message_data;
static int message_size;

static void put16(uint8_t *to, unsigned value)
{
    to[0] = value;
    to[1] = value >> 8;
}

static unsigned get16(const uint8_t *from)
{
    return from[0] | from[1] << 8;
}

static void put32(uint8_t *to, uint32_t value)
{
    put16(to, value & 0xFFFF);
    put16(to + 2, value >> 16);
}

static uint32_t get32(const uint8_t *from)
{
    return get16(from) | (uint32_t)get16(from + 2) << 16;
}

static uint32_t mix(uint32_t value)
{
    value *= 2654435761u;
    return value ^ value >> 15;
}

/* ---- Sending ---- */

static bool send_packet(enum packet_type type, unsigned number,
                        const void *data, int size)
{
    static uint8_t out[PLAYER_LINK_MESSAGE_MAX];

    out[0] = type;
    put16(out + 1, number);
    put16(out + 3, received_number);
    told_number = received_number;
    if (size > 0)
        memcpy(out + PACKET_HEADER, data, size);
    return radio->send(0, out, PACKET_HEADER + size) == PLAYER_LINK_OK;
}

static void send_hello(void)
{
    uint8_t hello[6] = { PROTOCOL, session.version };

    put32(hello + 2, session.match);
    send_packet(PACKET_HELLO, 0, hello, sizeof(hello));
}

static struct kept *kept_at(int index)
{
    return &kept[(kept_first + index) % KEPT_MAX];
}

static void send_kept(void)
{
    while (kept_sent < kept_count)
    {
        const struct kept *next = kept_at(kept_sent);
        if (!send_packet(PACKET_KEPT, next->number, next->data, next->size))
            return;
        kept_sent++;
    }
}

static bool keep(enum kept_type type, const void *data, int size)
{
    struct kept *entry;

    if (kept_count == KEPT_MAX || size > mp_message_max())
        return false;
    entry = kept_at(kept_count++);
    entry->number = ++next_number;
    entry->size = 1 + size;
    entry->data[0] = type;
    memcpy(entry->data + 1, data, size);
    if (session.greeted)
        send_kept();
    return true;
}

static void acknowledge(uint16_t number)
{
    while (kept_count > 0 && (int16_t)(number - kept_at(0)->number) >= 0)
    {
        kept_first = (kept_first + 1) % KEPT_MAX;
        kept_count--;
        if (kept_sent > 0)
            kept_sent--;
    }
}

/* ---- Coming together and parting ---- */

static void hang_up(void)
{
    radio->disconnect();
    session.linked = session.greeted = false;
    kept_sent = 0;
}

static void forget_player(void)
{
    kept_first = kept_count = kept_sent = 0;
    next_number = received_number = told_number = 0;
    session.started = false;
    session.match = 0;
    session.round_trip = 0;
    memset(session.options, 0, sizeof(session.options));
}

static enum mp_event to_lobby(enum mp_problem problem, enum mp_event event)
{
    hang_up();
    forget_player();
    session.problem = problem;
    session.state = MP_LOBBY;
    session.search_again = clock_ms();
    return event;
}

/* A link has come up: ours, or somebody called */
static void begin_greeting(void)
{
    session.linked = true;
    session.greeted = session.away = false;
    session.greeting_until = clock_ms() + GREETING_MS;
    session.heard = clock_ms();
    session.ping_at = clock_ms() + PING_MS;
    kept_sent = 0;
    if (session.state != MP_RECONNECTING)
    {
        session.problem = MP_PROBLEM_NONE;
        session.host = radio->is_caller();
        session.state = MP_JOINING;
        if (session.host)
            session.match = mix(clock_ms()) | 1;
    }
    if (session.host)           /* the other side answers with its own */
        send_hello();
}

static enum mp_event link_broke(void)
{
    if (session.state == MP_JOINING)
        return to_lobby(MP_PROBLEM_NO_ANSWER, MP_EVENT_NOT_JOINED);
    if (!session.started)
        return to_lobby(MP_PROBLEM_LOST, MP_EVENT_LEFT);
    hang_up();
    session.redial_at = clock_ms();
    if (session.state == MP_RECONNECTING)
    {
        session.redial_at += REDIAL_MS;
        return MP_EVENT_NONE;
    }
    session.state = MP_RECONNECTING;
    session.give_up_at = clock_ms() + GIVE_UP_MS;
    return MP_EVENT_PAUSED;
}

static enum mp_event wrong_version(void)
{
    if (session.state != MP_JOINING)
        return link_broke();
    if (session.host)
        return to_lobby(MP_PROBLEM_VERSION, MP_EVENT_NOT_JOINED);
    /* So that they can tell why, too. They end the link once they have it,
     * or else the greeting's time runs out. */
    send_hello();
    session.problem = MP_PROBLEM_VERSION;
    return MP_EVENT_NONE;
}

static enum mp_event enter_room(void)
{
    const char *name = radio->peer_name(0);

    for (int i = 0; i < PLAYER_LINK_NAME_MAX - 1; i++)
        session.opponent[i] = name[i];
    session.opponent[PLAYER_LINK_NAME_MAX - 1] = '\0';
    session.problem = MP_PROBLEM_NONE;
    session.state = MP_ROOM;
    if (session.host)
        send_packet(PACKET_OPTIONS, 0, session.options, MP_OPTIONS_MAX);
    return MP_EVENT_JOINED;
}

/* The host greets first and the other answers. Comes again on a link that
 * broke and was made anew before we noticed. */
static enum mp_event take_hello(const uint8_t *data, int size)
{
    uint32_t match;

    if (size < 6 || data[0] != PROTOCOL || data[1] != session.version)
        return wrong_version();
    match = get32(data + 2);
    if (session.state == MP_JOINING && !session.host)
        session.match = match;
    if (match != session.match)         /* someone else, or they started anew */
        return link_broke();
    acknowledge(get16(packet + 3));
    kept_sent = 0;
    if (!session.host)
        send_hello();
    session.greeted = true;
    send_kept();
    if (session.state == MP_JOINING)
        return enter_room();
    if (session.state != MP_RECONNECTING)
        return MP_EVENT_NONE;
    session.state = MP_PLAYING;
    return MP_EVENT_RESUMED;
}

/* ---- Receiving ---- */

static enum mp_event take_kept(unsigned number, const uint8_t *data, int size)
{
    if ((uint16_t)(received_number + 1) != number || size < 1)
        return MP_EVENT_NONE;           /* had it before the link broke */
    received_number = number;
    /* Most games answer a move soon, and that carries it */
    if ((uint16_t)(received_number - told_number) >= KEPT_MAX / 4)
        send_packet(PACKET_ACKNOWLEDGE, 0, NULL, 0);
    if (data[0] == KEPT_START && size == 5 + MP_OPTIONS_MAX)
    {
        session.seed = get32(data + 1);
        memcpy(session.options, data + 5, MP_OPTIONS_MAX);
        session.started = true;
        session.state = MP_PLAYING;
        return MP_EVENT_START;
    }
    if (data[0] != KEPT_GAME || !session.started)
        return MP_EVENT_NONE;
    message_data = data + 1;
    message_size = size - 1;
    return MP_EVENT_MESSAGE;
}

static void take_pong(const uint8_t *data)
{
    int took = (uint32_t)clock_ms() - get32(data);

    if (took < 0 || took > SILENCE_MS)
        return;
    session.round_trip = session.round_trip == 0 ? took + 1
                       : (session.round_trip * 3 + took) / 4 + 1;
    if (session.delay_count == 0 || took < session.delay_shortest)
        session.delay_shortest = took;
    if (took > session.delay_longest)
        session.delay_longest = took;
    session.delay_sum += took;
    session.delay_count++;
}

static enum mp_event take_packet(int size)
{
    const uint8_t *data = packet + PACKET_HEADER;

    if (size < PACKET_HEADER)
        return MP_EVENT_NONE;
    size -= PACKET_HEADER;
    session.heard = clock_ms();
    session.away = packet[0] == PACKET_AWAY;
    if (packet[0] == PACKET_LEAVE)
        return session.state == MP_JOINING
             ? to_lobby(MP_PROBLEM_NO_ANSWER, MP_EVENT_NOT_JOINED)
             : to_lobby(MP_PROBLEM_LEFT, MP_EVENT_LEFT);
    if (packet[0] == PACKET_HELLO)
        return session.greeted && session.host ? MP_EVENT_NONE
                                               : take_hello(data, size);
    if (!session.greeted)
        return MP_EVENT_NONE;

    acknowledge(get16(packet + 3));
    switch (packet[0])
    {
    case PACKET_KEPT:
        return take_kept(get16(packet + 1), data, size);
    case PACKET_LATEST:
        message_data = data;
        message_size = size;
        return session.state == MP_PLAYING ? MP_EVENT_MESSAGE : MP_EVENT_NONE;
    case PACKET_OPTIONS:
        if (size != MP_OPTIONS_MAX || session.host)
            return MP_EVENT_NONE;
        memcpy(session.options, data, MP_OPTIONS_MAX);
        return MP_EVENT_OPTIONS;
    case PACKET_PING:
        if (size == 4)
            send_packet(PACKET_PONG, 0, data, 4);
        return MP_EVENT_NONE;
    case PACKET_PONG:
        if (size == 4)
            take_pong(data);
        return MP_EVENT_NONE;
    }
    return MP_EVENT_NONE;
}

/* ---- What is due ---- */

static enum mp_event poll_lobby(enum player_link_state state)
{
    struct player_link_found list[PLAYER_LINK_FOUND_MAX];
    int count = radio->found(list, PLAYER_LINK_FOUND_MAX);
    bool searching = state == PLAYER_LINK_SEARCHING;
    bool changed = count != session.found_before
                 || searching != session.was_searching;

    if (session.was_searching && !searching)
        session.search_again = clock_ms() + SEARCH_PAUSE_MS
                             + mix(clock_ms()) % SEARCH_PAUSE_VARY;
    session.was_searching = searching;
    session.found_before = count;
    if (session.search && state == PLAYER_LINK_IDLE
        && clock_ms() - session.search_again >= 0)
        radio->search();
    return changed ? MP_EVENT_FOUND : MP_EVENT_NONE;
}

static enum mp_event poll_reconnecting(enum player_link_state state)
{
    long now = clock_ms();

    if (now - session.give_up_at >= 0)
        return to_lobby(MP_PROBLEM_LOST, MP_EVENT_LEFT);
    /* One side calls, the one that did at first; the other waits. */
    if (session.host && state == PLAYER_LINK_IDLE
        && now - session.redial_at >= 0)
    {
        session.redial_at = now + REDIAL_MS;
        radio->connect(&session.address);
    }
    return MP_EVENT_NONE;
}

static enum mp_event poll_connected(void)
{
    long now = clock_ms();
    uint8_t stamp[4];

    if (!session.greeted && now - session.greeting_until >= 0)
        return session.problem == MP_PROBLEM_VERSION
             ? to_lobby(MP_PROBLEM_VERSION, MP_EVENT_NOT_JOINED)
             : link_broke();
    if (now - session.heard >= (session.away ? AWAY_MS : SILENCE_MS))
        return link_broke();
    if (session.greeted && now - session.ping_at >= 0)
    {
        session.ping_at = now + PING_MS;
        put32(stamp, now);
        send_packet(PACKET_PING, 0, stamp, sizeof(stamp));
    }
    if (session.greeted)
        send_kept();
    return MP_EVENT_NONE;
}

/* Notices links that came up or went away since the last time */
static enum mp_event follow_link(enum player_link_state state)
{
    if (state == PLAYER_LINK_CONNECTED)
    {
        if (!session.linked)
            begin_greeting();
        return MP_EVENT_NONE;
    }
    if (state == PLAYER_LINK_CONNECTING)
        return MP_EVENT_NONE;
    if (session.state == MP_JOINING && session.problem == MP_PROBLEM_VERSION)
        return to_lobby(MP_PROBLEM_VERSION, MP_EVENT_NOT_JOINED);
    if (session.state == MP_JOINING || session.linked)
        return link_broke();
    return MP_EVENT_NONE;
}

static enum mp_event receive_packets(void)
{
    enum mp_event event;
    int size;

    while (session.linked
           && (size = radio->receive(NULL, packet, sizeof(packet))) != 0)
    {
        event = take_packet(size);
        if (event != MP_EVENT_NONE)
            return event;
    }
    return MP_EVENT_NONE;
}

enum mp_event mp_poll(void)
{
    enum mp_event event;
    enum player_link_state state;

    if (session.state == MP_CLOSED)
        return MP_EVENT_NONE;
    if (clock_ms() - session.polled >= NOT_POLLED_MS)
        session.heard = clock_ms();
    session.polled = clock_ms();
    /* If this says that the link has ended, all its messages are here: read
     * them before acting on it, one may be the other player's goodbye */
    state = radio->state();
    event = receive_packets();
    if (event != MP_EVENT_NONE)
        return event;
    event = follow_link(state);
    if (event != MP_EVENT_NONE)
        return event;
    if (session.linked)
        return poll_connected();
    if (session.state == MP_LOBBY)
        return poll_lobby(state);
    if (session.state == MP_RECONNECTING)
        return poll_reconnecting(state);
    return MP_EVENT_NONE;
}

/* ---- For the game ---- */

int mp_open(const struct player_link_api *link, long (*now_ms)(void),
            const char *game, int version, const char *my_name)
{
    int result;

    radio = link;
    clock_ms = now_ms;
    result = radio->open(game, my_name);
    if (result != PLAYER_LINK_OK)
        return result;
    memset(&session, 0, sizeof(session));
    session.version = version;
    forget_player();
    session.state = MP_LOBBY;
    session.search_again = clock_ms();
    return PLAYER_LINK_OK;
}

/* A moment for the last packet to leave the player: nobody polls after it */
static void let_it_out(void)
{
    long until = clock_ms() + 300;

    while (radio->send_waiting(0) > 0 && clock_ms() - until < 0)
        ;
}

void mp_leave(void)
{
    if (session.state == MP_CLOSED || session.state == MP_LOBBY)
        return;
    if (session.greeted && send_packet(PACKET_LEAVE, 0, NULL, 0))
        let_it_out();
    to_lobby(MP_PROBLEM_NONE, MP_EVENT_NONE);
}

void mp_close(void)
{
    if (session.state == MP_CLOSED)
        return;
    mp_leave();
    radio->close();
    session.state = MP_CLOSED;
}

enum mp_state mp_state(void) { return session.state; }
enum mp_problem mp_problem(void) { return session.problem; }

void mp_search(bool on)
{
    session.search = on;
    if (!on && session.state == MP_LOBBY)
        radio->search_stop();
}

bool mp_is_searching(void) { return session.was_searching; }

int mp_found(struct player_link_found *list, int max)
{
    return radio->found(list, max);
}

void mp_join(const struct player_link_address *who)
{
    if (session.state != MP_LOBBY)
        return;
    session.address = *who;
    session.problem = MP_PROBLEM_NONE;
    if (radio->connect(who) == PLAYER_LINK_OK)
        session.state = MP_JOINING;
}

const char *mp_opponent(void) { return session.opponent; }
bool mp_is_host(void) { return session.host; }
uint32_t mp_seed(void) { return session.seed; }
int mp_round_trip(void) { return session.round_trip; }

void mp_delays_restart(void)
{
    session.delay_count = session.delay_shortest = session.delay_longest = 0;
    session.delay_sum = 0;
}

struct mp_delays mp_delays(void)
{
    int count = session.delay_count;

    return (struct mp_delays){
        .count = count, .shortest = session.delay_shortest,
        .average = count > 0 ? session.delay_sum / count : 0,
        .longest = session.delay_longest,
    };
}

int mp_option(int index)
{
    return index >= 0 && index < MP_OPTIONS_MAX ? session.options[index] : 0;
}

void mp_set_option(int index, int value)
{
    if (!session.host || !session.greeted || index < 0
        || index >= MP_OPTIONS_MAX)
        return;
    session.options[index] = value;
    send_packet(PACKET_OPTIONS, 0, session.options, MP_OPTIONS_MAX);
}

void mp_start(uint32_t seed)
{
    uint8_t start[4 + MP_OPTIONS_MAX];

    if (!session.host || !session.greeted)
        return;
    put32(start, seed);
    memcpy(start + 4, session.options, MP_OPTIONS_MAX);
    if (!keep(KEPT_START, start, sizeof(start)))
        return;
    session.seed = seed;
    session.started = true;
    session.state = MP_PLAYING;
}

int mp_message_max(void)
{
    int room = radio->message_max() - PACKET_HEADER - 1;
    return room < MP_MESSAGE_MAX ? room : MP_MESSAGE_MAX;
}

bool mp_send(const void *data, int size)
{
    return session.started && keep(KEPT_GAME, data, size);
}

bool mp_send_latest(const void *data, int size)
{
    return session.state == MP_PLAYING && session.greeted
        && size <= mp_message_max()
        && send_packet(PACKET_LATEST, 0, data, size);
}

void mp_away(void)
{
    if (session.greeted && send_packet(PACKET_AWAY, 0, NULL, 0))
        let_it_out();
}

int mp_send_waiting(void)
{
    return session.linked ? radio->send_waiting(0) : 0;
}

const void *mp_message(int *size)
{
    *size = message_size;
    return message_data;
}
