/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tests of the link between simulators: every player is a process of its own.
 * Run with "make -C apps/plugins/bluetooth/tests". */
#include "two_players.h"

static bool wait_state(enum player_link_state wanted, int ms)
{
    for (long end = now_ms() + ms; now_ms() < end; sleep_ms(2))
        if (link_api->state() == wanted)
            return true;
    return false;
}

static int receive_soon(char *text, size_t max, int ms)
{
    int size = 0;
    for (long end = now_ms() + ms; now_ms() < end && size == 0; sleep_ms(1))
        size = link_api->receive(NULL, text, max);
    return size;
}

/* Searches until it finds `name` */
static struct player_link_found find(const char *name)
{
    struct player_link_found list[PLAYER_LINK_FOUND_MAX];
    for (int attempt = 0; attempt < 20; attempt++)
    {
        CHECK(link_api->search() == PLAYER_LINK_OK);
        CHECK(wait_state(PLAYER_LINK_IDLE, 2000));
        int count = link_api->found(list, PLAYER_LINK_FOUND_MAX);
        for (int i = 0; i < count; i++)
            if (strcmp(list[i].name, name) == 0)
                return list[i];
    }
    CHECK(!"found");
    exit(1);
}

static void open_as(const char *service)
{
    CHECK(link_api->open(service, role) == PLAYER_LINK_OK);
}

/* ---- 500 messages each way arrive once, whole and in order ---- */

#define MANY 500

static void exchange(void)
{
    char out[PLAYER_LINK_MESSAGE_MAX], in[PLAYER_LINK_MESSAGE_MAX];
    int sent = 0, received = 0;

    for (long end = now_ms() + 20000;
         now_ms() < end && (sent < MANY || received < MANY
                            || link_api->send_waiting(0) > 0); sleep_ms(1))
    {
        int size = 4 + sent * 7 % (link_api->message_max() - 3);
        memset(out, sent, size);
        memcpy(out, &sent, 4);
        if (sent < MANY)
        {
            int result = link_api->send(0, out, size);
            CHECK(result == PLAYER_LINK_OK || result == PLAYER_LINK_ERR_FULL);
            sent += result == PLAYER_LINK_OK;
        }
        while ((size = link_api->receive(NULL, in, sizeof(in))) > 0)
        {
            int number;
            memcpy(&number, in, 4);
            CHECK(number == received);
            CHECK(size == 4 + number * 7 % (link_api->message_max() - 3));
            CHECK(size == 4 || in[size - 1] == (char)number);
            received++;
        }
        CHECK(size == 0);
    }
    CHECK(sent == MANY && received == MANY);
}

static void many_caller(void)
{
    open_as("games");
    struct player_link_found found = find("answerer");
    CHECK(found.same_service && found.service_known);
    CHECK(link_api->connect(&found.address) == PLAYER_LINK_OK);
    CHECK(wait_state(PLAYER_LINK_CONNECTED, 2000));
    CHECK(link_api->is_caller() && link_api->peers() == 1);
    CHECK(strcmp(link_api->peer_name(0), "answerer") == 0);
    CHECK(link_api->send(0, "x", PLAYER_LINK_MESSAGE_MAX + 1)
          == PLAYER_LINK_ERR_SIZE);
    exchange();
    sleep_ms(300);
    link_api->disconnect();
    CHECK(link_api->end_reason() == PLAYER_LINK_END_LOCAL);
}

static void many_answerer(void)
{
    char text[8];
    open_as("games");
    CHECK(wait_state(PLAYER_LINK_CONNECTED, 5000));
    CHECK(!link_api->is_caller());
    exchange();
    receive_soon(text, sizeof(text), 1000);
    CHECK(link_api->state() == PLAYER_LINK_IDLE);
    CHECK(link_api->end_reason() == PLAYER_LINK_END_PEER);
}

/* ---- Both call at the same moment: one link, and they agree on it ---- */

static void both_call(void)
{
    char mine = 0, theirs = 0;
    open_as("games");
    struct player_link_found found =
        find(strcmp(role, "first") == 0 ? "second" : "first");
    /* the same moment for both: the next full 500 ms, twice on */
    sleep_ms(1000 - now_ms() % 500);
    link_api->connect(&found.address);
    CHECK(wait_state(PLAYER_LINK_CONNECTED, 3000));
    sleep_ms(50);
    mine = link_api->is_caller() ? 'c' : 'a';
    CHECK(link_api->send(0, &mine, 1) == PLAYER_LINK_OK);
    CHECK(receive_soon(&theirs, 1, 2000) == 1);
    CHECK(mine != theirs);
    while (link_api->send_waiting(0) > 0)
        sleep_ms(1);
    sleep_ms(200);
}

/* ---- One sends all it can while the other doesn't read ---- */

static void eager_caller(void)
{
    int sent = 0;
    open_as("games");
    struct player_link_found found = find("answerer");
    link_api->connect(&found.address);
    CHECK(wait_state(PLAYER_LINK_CONNECTED, 2000));
    for (long end = now_ms() + 6000; now_ms() < end && sent < 200; sleep_ms(1))
        if (link_api->send(0, &sent, sizeof(sent)) == PLAYER_LINK_OK)
            sent++;
    CHECK(sent == 200);
    while (link_api->send_waiting(0) > 0)
        sleep_ms(1);
    sleep_ms(300);
}

static void busy_answerer(void)
{
    int number;
    open_as("games");
    CHECK(wait_state(PLAYER_LINK_CONNECTED, 5000));
    sleep_ms(1500);                     /* in a menu */
    for (int i = 0; i < 200; i++)
    {
        CHECK(receive_soon((char *)&number, sizeof(number), 2000)
              == sizeof(number));
        CHECK(number == i);
    }
}

#ifndef FINDS_OWN_SERVICE_ONLY
/* ---- Another service, a busy player and one that has gone ---- */

static void refused_caller(void)
{
    open_as("talk");
    struct player_link_found found = find("answerer");
    CHECK(!found.same_service);
    CHECK(link_api->connect(&found.address) == PLAYER_LINK_OK);
    CHECK(wait_state(PLAYER_LINK_IDLE, 3000));
    CHECK(link_api->end_reason() == PLAYER_LINK_END_NO_ANSWER);
    found.address.bytes[5] ^= 0x55;
    CHECK(link_api->connect(&found.address) == PLAYER_LINK_OK);
    CHECK(wait_state(PLAYER_LINK_IDLE, 3000));
    CHECK(link_api->end_reason() == PLAYER_LINK_END_NO_ANSWER);
}

static void refused_answerer(void)
{
    open_as("games");
    CHECK(!wait_state(PLAYER_LINK_CONNECTED, 1500));
}

#endif /* FINDS_OWN_SERVICE_ONLY */

/* ---- The link breaks (ROCKBOX_LINK_LOSE on one side) ---- */

static void lost_caller(void)
{
    char text[8];
    setenv("ROCKBOX_LINK_LOSE", "200", 1);
    open_as("games");
    struct player_link_found found = find("answerer");
    link_api->connect(&found.address);
    CHECK(wait_state(PLAYER_LINK_CONNECTED, 2000));
    receive_soon(text, sizeof(text), 1000);
    CHECK(link_api->end_reason() == PLAYER_LINK_END_LOST);
    CHECK(link_api->send(0, "x", 1) == PLAYER_LINK_ERR_STATE);
}

static void lost_answerer(void)
{
    char text[8];
    open_as("games");
    CHECK(wait_state(PLAYER_LINK_CONNECTED, 5000));
    receive_soon(text, sizeof(text), 1000);
    CHECK(link_api->end_reason() == PLAYER_LINK_END_LOST);
}

int main(void)
{
    int failed = 0;

    setvbuf(stdout, NULL, _IONBF, 0);
    setenv("ROCKBOX_LINK_SEARCH", "50", 1);
    setenv("ROCKBOX_LINK_DELAY", "1-20", 1);
    failed |= run("500 messages each way", "caller", many_caller,
                  "answerer", many_answerer);
    for (int i = 0; i < 5; i++)
        failed |= run("both call at once", "first", both_call,
                      "second", both_call);
    failed |= run("one doesn't read for a while", "caller", eager_caller,
                  "answerer", busy_answerer);
#ifndef FINDS_OWN_SERVICE_ONLY
    failed |= run("another service, and nobody", "caller", refused_caller,
                  "answerer", refused_answerer);
#endif
    failed |= run("a lost link", "caller", lost_caller,
                  "answerer", lost_answerer);
    return failed;
}
