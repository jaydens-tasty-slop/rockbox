/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tests of multiplayer/mp_session.c over the link between simulators */
#include "two_players.h"
#include "mp_session.h"

/* Polls until `wanted` comes; what comes before must be harmless */
static void expect(enum mp_event wanted, int ms)
{
    enum mp_event event = MP_EVENT_NONE;
    for (long end = now_ms() + ms; now_ms() < end; sleep_ms(1))
        while ((event = mp_poll()) != MP_EVENT_NONE)
        {
            if (event == wanted)
                return;
            if (event != MP_EVENT_FOUND && event != MP_EVENT_OPTIONS)
                printf("  %s: event %d while waiting for %d\n",
                       role, event, wanted);
        }
    printf("  %s: event %d did not come, state %d\n", role, wanted, mp_state());
    _exit(1);
}

static void open_game(int version)
{
    CHECK(mp_open(link_api, now_ms, "chess", version, role)
          == PLAYER_LINK_OK);
}

/* As the lobby does it: search until someone shows, then join them */
static void join_someone(void)
{
    struct player_link_found list[4];
    mp_search(true);
    for (long end = now_ms() + 5000; now_ms() < end; sleep_ms(1))
    {
        mp_poll();
        if (mp_found(list, 4) > 0)
        {
            mp_join(&list[0].address);
            return;
        }
    }
    CHECK(!"found someone");
}

static void poll_for(int ms)
{
    for (long end = now_ms() + ms; now_ms() < end; sleep_ms(1))
        while (mp_poll() != MP_EVENT_NONE)
            ;
}

/* ---- A whole evening: room, options, two matches, leaving ---- */

static void evening_host(void)
{
    open_game(1);
    join_someone();
    expect(MP_EVENT_JOINED, 3000);
    CHECK(mp_is_host() && mp_state() == MP_ROOM);
    CHECK(strcmp(mp_opponent(), "guest") == 0);
    mp_set_option(1, 7);
    for (int match = 0; match < 2; match++)
    {
        int size;
        mp_start(1000 + match);
        CHECK(mp_state() == MP_PLAYING);
        CHECK(mp_send("move", 5));
        expect(MP_EVENT_MESSAGE, 2000);
        CHECK(memcmp(mp_message(&size), "reply", 6) == 0 && size == 6);
    }
    poll_for(1500);
    CHECK(mp_round_trip() > 0 && mp_round_trip() < 500);
    mp_leave();
    CHECK(mp_state() == MP_LOBBY);
    mp_close();
}

static void evening_guest(void)
{
    open_game(1);
    expect(MP_EVENT_JOINED, 8000);
    CHECK(!mp_is_host() && strcmp(mp_opponent(), "host") == 0);
    for (int match = 0; match < 2; match++)
    {
        int size;
        expect(MP_EVENT_START, 3000);
        CHECK(mp_seed() == 1000u + match && mp_option(1) == 7);
        expect(MP_EVENT_MESSAGE, 2000);
        CHECK(memcmp(mp_message(&size), "move", 5) == 0 && size == 5);
        CHECK(mp_send("reply", 6));
    }
    expect(MP_EVENT_LEFT, 4000);
    CHECK(mp_problem() == MP_PROBLEM_LEFT && mp_state() == MP_LOBBY);
    mp_close();
}

/* ---- The link breaks again and again: nothing is lost or doubled ---- */

#define MOVES 400

static void play_through(int *paused)
{
    int sent = 0, received = 0, size;

    for (long end = now_ms() + 40000; now_ms() < end
         && (sent < MOVES || received < MOVES); sleep_ms(1))
    {
        enum mp_event event;
        int move[20] = { sent };
        if (sent < MOVES && mp_send(move, sizeof(move)))
            sent++;
        while ((event = mp_poll()) != MP_EVENT_NONE)
        {
            CHECK(event != MP_EVENT_LEFT);
            *paused += event == MP_EVENT_PAUSED;
            if (event != MP_EVENT_MESSAGE)
                continue;
            memcpy(move, mp_message(&size), sizeof(move));
            CHECK(size == sizeof(move) && move[0] == received);
            received++;
        }
    }
    CHECK(sent == MOVES && received == MOVES);
}

static void breaking_host(void)
{
    int paused = 0;
    setenv("ROCKBOX_LINK_LOSE", "150", 1);
    open_game(1);
    join_someone();
    expect(MP_EVENT_JOINED, 3000);
    mp_start(5);
    play_through(&paused);
    CHECK(paused >= 3);
    poll_for(3000);
    mp_close();
}

static void breaking_guest(void)
{
    int paused = 0;
    open_game(1);
    expect(MP_EVENT_JOINED, 8000);
    expect(MP_EVENT_START, 8000);
    play_through(&paused);
    poll_for(3000);
    mp_close();
}

/* ---- Different versions: both are told ---- */

static void version_host(void)
{
    open_game(2);
    join_someone();
    expect(MP_EVENT_NOT_JOINED, 8000);
    CHECK(mp_problem() == MP_PROBLEM_VERSION && mp_state() == MP_LOBBY);
    mp_close();
}

static void version_guest(void)
{
    open_game(1);
    expect(MP_EVENT_NOT_JOINED, 9000);
    CHECK(mp_problem() == MP_PROBLEM_VERSION && mp_state() == MP_LOBBY);
    mp_close();
}

/* ---- One player vanishes in a match ---- */

static void vanishing_host(void)
{
    open_game(1);
    join_someone();
    expect(MP_EVENT_JOINED, 3000);
    mp_start(5);
    poll_for(300);
    link_api->close();          /* without a word */
}

static void vanishing_guest(void)
{
    open_game(1);
    expect(MP_EVENT_JOINED, 8000);
    expect(MP_EVENT_START, 3000);
    expect(MP_EVENT_PAUSED, 3000);
    expect(MP_EVENT_LEFT, GIVE_UP_MS + 1000);
    CHECK(mp_problem() == MP_PROBLEM_LOST);
    mp_close();
}

/* ---- One types for longer than the silence that breaks a link ---- */

static void typing_host(void)
{
    open_game(1);
    join_someone();
    expect(MP_EVENT_JOINED, 3000);
    mp_start(5);
    poll_for(300);
    mp_away();
    sleep_ms(8000);
    CHECK(mp_send("typed", 6));
    poll_for(1500);
    CHECK(mp_state() == MP_PLAYING);
    mp_close();
}

static void typing_guest(void)
{
    open_game(1);
    expect(MP_EVENT_JOINED, 8000);
    expect(MP_EVENT_START, 3000);
    for (long end = now_ms() + 12000; now_ms() < end; sleep_ms(1))
    {
        enum mp_event event = mp_poll();
        CHECK(event != MP_EVENT_PAUSED && event != MP_EVENT_LEFT);
        if (event == MP_EVENT_MESSAGE)
        {
            expect(MP_EVENT_LEFT, 5000);
            CHECK(mp_problem() == MP_PROBLEM_LEFT);
            mp_close();
            return;
        }
    }
    CHECK(!"the message came");
}

/* ---- One leaves with the other's messages still unread ---- */

static void leaving_host(void)
{
    open_game(1);
    join_someone();
    expect(MP_EVENT_JOINED, 3000);
    mp_start(5);
    poll_for(200);
    mp_away();
    sleep_ms(500);                      /* "Leave the game?" */
    mp_leave();
    sleep_ms(300);
}

static void leaving_guest(void)
{
    enum mp_event event = MP_EVENT_NONE;

    open_game(1);
    expect(MP_EVENT_JOINED, 8000);
    expect(MP_EVENT_START, 5000);
    for (long end = now_ms() + 3000;
         now_ms() < end && event != MP_EVENT_LEFT && event != MP_EVENT_PAUSED;
         sleep_ms(30))                  /* as often as a plugin */
    {
        if (now_ms() < end - 2500)      /* then it only listens */
            mp_send_latest("talk", 4);
        event = mp_poll();
    }
    CHECK(event == MP_EVENT_LEFT);
    CHECK(mp_problem() == MP_PROBLEM_LEFT);
}

/* ---- A move before the start is left out, and the match goes on ---- */

static void raw_send(int type, int number, const void *data, int size)
{
    uint8_t out[64] = { type, number, number >> 8, 0, 0 };

    memcpy(out + 5, data, size);
    for (long end = now_ms() + 1000; now_ms() < end; sleep_ms(1))
        if (link_api->send(0, out, 5 + size) == PLAYER_LINK_OK)
            return;
    CHECK(!"sent");
}

/* The link between simulators only moves when it is asked something */
static void wait_on_link(int ms)
{
    for (long end = now_ms() + ms; now_ms() < end; sleep_ms(1))
        link_api->state();
}

/* Writes mp_session.c's packets itself */
static void hasty_host(void)
{
    static const uint8_t hello[] = { 1, 1, 9, 0, 0, 0 };
    static const uint8_t early[] = { 0, 'e' }, move[] = { 0, 'm' };
    static const uint8_t start_at_5[5 + MP_OPTIONS_MAX] = { 1, 5 };
    struct player_link_found list[PLAYER_LINK_FOUND_MAX];
    uint8_t in[PLAYER_LINK_MESSAGE_MAX];
    long end = now_ms() + 5000;

    CHECK(link_api->open("chess", role) == PLAYER_LINK_OK);
    while (link_api->found(list, PLAYER_LINK_FOUND_MAX) == 0)
    {
        CHECK(now_ms() < end);
        if (link_api->state() == PLAYER_LINK_IDLE)
            link_api->search();
        sleep_ms(1);
    }
    link_api->search_stop();
    while (link_api->connect(&list[0].address) != PLAYER_LINK_OK)
    {
        CHECK(now_ms() < end);
        sleep_ms(1);
    }
    while (link_api->state() != PLAYER_LINK_CONNECTED)
    {
        CHECK(now_ms() < end);
        sleep_ms(1);
    }
    raw_send(1, 0, hello, sizeof(hello));
    while (link_api->receive(NULL, in, sizeof(in)) <= 0 || in[0] != 1)
    {
        CHECK(now_ms() < end);
        sleep_ms(1);
    }
    raw_send(3, 1, early, sizeof(early));
    wait_on_link(300);
    raw_send(3, 2, start_at_5, sizeof(start_at_5));
    raw_send(3, 3, move, sizeof(move));
    wait_on_link(1000);
}

static void patient_guest(void)
{
    enum mp_event event;
    bool started = false;
    int size;

    open_game(1);
    expect(MP_EVENT_JOINED, 8000);
    for (long end = now_ms() + 3000; now_ms() < end; sleep_ms(1))
    {
        event = mp_poll();
        if (event == MP_EVENT_START)
            started = true;
        if (event != MP_EVENT_MESSAGE)
            continue;
        CHECK(started);
        CHECK(memcmp(mp_message(&size), "m", 1) == 0 && size == 1);
        return;
    }
    CHECK(!"the move came");
}

int main(void)
{
    int failed = 0;

    setvbuf(stdout, NULL, _IONBF, 0);
    setenv("ROCKBOX_LINK_SEARCH", "50", 1);
    setenv("ROCKBOX_LINK_DELAY", "1-20", 1);
    failed |= run("room, options, two matches", "host", evening_host,
                  "guest", evening_guest);
    failed |= run("a link that keeps breaking", "host", breaking_host,
                  "guest", breaking_guest);
    failed |= run("different versions", "host", version_host,
                  "guest", version_guest);
    failed |= run("a player who vanishes", "host", vanishing_host,
                  "guest", vanishing_guest);
    failed |= run("typing without polling", "host", typing_host,
                  "guest", typing_guest);
    for (int i = 0; i < 3; i++)
        failed |= run("leaving with messages unread", "host", leaving_host,
                      "guest", leaving_guest);
    failed |= run("a move before the start", "host", hasty_host,
                  "guest", patient_guest);
    return failed;
}
