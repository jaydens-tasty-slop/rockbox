/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Test of the link between two players (player_link.h) over the Bluetooth
 * stack: one runs bt_link_test(true), the other bt_link_test(false), first.
 * The caller searches and calls; both send MANY messages and check what
 * they get; the caller times PINGS round trips, hangs up and calls again by
 * address. Players: "bt stack link call|wait" in the dev shell. Simulators
 * on `arb bt-peer players`: $ROCKBOX_BT_TEST "on=2 link=call|wait". Lines
 * start with "link-test:"; the last says PASS or FAIL. */
#include "config.h"
#ifdef HAVE_BT_LINK
#include <stdio.h>
#include <string.h>
#include "kernel.h"
#include "player_link.h"
#include "system.h"
#include "dev_shell.h"
#ifdef HAVE_DEVLOG
#include "devlog.h"
#define say dev_log
#else
#define say(fmt, ...) fprintf(stderr, fmt "\n", ##__VA_ARGS__)
#endif

#define MANY    500
#define PINGS   100
#define SLOW    (HZ / 20)       /* a round trip a player would notice */
#define HOG     (HZ * 15 / 100)
#define HOG_EVERY 50
#define SEARCHES 10
#define PATIENCE (30 * HZ)
#define RECALL  (45 * HZ)       /* a game calls this long after a lost link */
enum { KIND_DATA = 'd', KIND_PING = 'p', KIND_PONG = 'q', KIND_DONE = 'e' };

static const struct player_link_api *const api = &player_link;
static unsigned char in[PLAYER_LINK_MESSAGE_MAX], out[PLAYER_LINK_MESSAGE_MAX];

static bool fail(const char *what)
{
    say("link-test: FAIL %s (state %d, end %d)", what,
            api->state(), api->end_reason());
    api->close();
    return false;
}

static bool wait_state(enum player_link_state wanted, long ticks)
{
    for (long end = current_tick + ticks; TIME_BEFORE(current_tick, end); sleep(1))
        if (api->state() == wanted)
            return true;
    return false;
}

static int message_size(int n)
{
    return 5 + n * 7 % (api->message_max() - 4);
}

static bool exchange(void)
{
    int sent = 0, got = 0, size;
    long start = current_tick;
    while (sent < MANY || got < MANY || api->send_waiting(0)) {
        if (TIME_AFTER(current_tick, start + PATIENCE) ||
            api->state() != PLAYER_LINK_CONNECTED) {
            say("link-test: sent %d, got %d", sent, got);
            return fail("exchange");
        }
        while (sent < MANY) {
            memset(out, sent, message_size(sent));
            out[0] = KIND_DATA;
            memcpy(out + 1, &sent, sizeof sent);
            if (api->send(0, out, message_size(sent)) != PLAYER_LINK_OK)
                break;
            sent++;
        }
        /* the caller's first ping may be right behind its last message */
        while (got < MANY &&
               (size = api->receive(NULL, in, sizeof in)) > 0) {
            int n;
            memcpy(&n, in + 1, sizeof n);
            if (in[0] != KIND_DATA || n != got || size != message_size(n) ||
                (size > 5 && in[size - 1] != (unsigned char)n))
                return fail("order or contents");
            /* a redraw or a card write that keeps the stack's thread waiting:
             * nothing may be lost meanwhile */
            if (++got % HOG_EVERY == HOG_EVERY / 2)
                for (long end = current_tick + HOG; TIME_BEFORE(current_tick, end);)
                    ;
        }
        sleep(1);
    }
    say("link-test: %d messages each way in %ld ms", MANY,
            (current_tick - start) * 1000 / HZ);
    return true;
}

/* Answers until the caller is done */
static bool echo(void)
{
    for (long end = current_tick + PATIENCE; TIME_BEFORE(current_tick, end); sleep(1))
        while (api->receive(NULL, in, sizeof in) > 0) {
            if (in[0] == KIND_DONE)
                return true;
            in[0] = KIND_PONG;
            api->send(0, in, 9);
        }
    return fail("echo");
}

static bool pings(void)
{
    long total = 0, worst = 0, slow = 0;
    for (int i = 0; i < PINGS; i++) {
        long start = current_tick;
        memset(out, 0, 9);
        out[0] = KIND_PING;
        api->send(0, out, 9);
        while (api->receive(NULL, in, sizeof in) <= 0) {
            if (TIME_AFTER(current_tick, start + 5 * HZ))
                return fail("ping");
            sleep(1);
        }
        total += current_tick - start;
        worst = MAX(worst, current_tick - start);
        slow += current_tick - start > SLOW;
    }
    out[0] = KIND_DONE;
    api->send(0, out, 9);
    say("link-test: round trip %ld ms, worst %ld ms, %ld of %d over "
        "%d ms", total * 1000 / HZ / PINGS, worst * 1000 / HZ, slow, PINGS,
        SLOW * 1000 / HZ);
    return true;
}

/* Call and expect it to end by itself for the reason why, or hang up at
 * once if that is this side's doing */
static bool failed_call(const struct player_link_address *a,
                        enum player_link_end why)
{
    long start = current_tick;
    if (api->connect(a) != PLAYER_LINK_OK)
        return fail("connect");
    if (why == PLAYER_LINK_END_LOCAL)
        api->disconnect();
    if (!wait_state(PLAYER_LINK_IDLE, PATIENCE) || api->end_reason() != why)
        return fail("a call that should not get through");
    say("link-test: call ended as it should (%d) after %ld ms",
            why, (current_tick - start) * 1000 / HZ);
    return true;
}

/* Call once a second until the other side is there, as a game does; how many
 * calls failed, or -1 */
static int reach(const struct player_link_address *a)
{
    long end = current_tick + RECALL;
    for (int failed = 0; TIME_BEFORE(current_tick, end); failed++) {
        long start = current_tick;
        if (api->connect(a) != PLAYER_LINK_OK)
            break;
        while (api->state() == PLAYER_LINK_CONNECTING)
            sleep(1);
        if (api->state() == PLAYER_LINK_CONNECTED)
            return failed;
        say("link-test: a call failed (%d) after %ld ms", api->end_reason(),
                (current_tick - start) * 1000 / HZ);
        sleep(HZ);
    }
    return -1;
}

static bool find(struct player_link_found *f)
{
    for (int i = 0; i < SEARCHES; i++) {
        if (api->search() != PLAYER_LINK_OK || !wait_state(PLAYER_LINK_IDLE, 15 * HZ))
            return fail("search");
        if (api->found(f, 1) == 1)
            return true;
        sleep(HZ);
    }
    return fail("nobody found");
}

void bt_link_test(bool caller)
{
    struct player_link_found f;
    if (api->open("link-test", caller ? "Caller" : "Waiter") != PLAYER_LINK_OK) {
        fail("open");
        return;
    }
    if (caller) {
        if (!find(&f))
            return;
        say("link-test: found \"%s\", %d dBm", f.name, f.rssi);
        struct player_link_address nobody = f.address;
        ((unsigned char *)&nobody)[0] ^= 0x40;
        if (!failed_call(&nobody, PLAYER_LINK_END_NO_ANSWER) ||
            !failed_call(&f.address, PLAYER_LINK_END_LOCAL))
            return;
    }
    int failed = 0;
    for (int call = 0; call < 2; call++) {
        if (caller) {
            int n = reach(&f.address);
            if (n < 0) {
                fail("connect");
                return;
            }
            failed += n;
        }
        if (!wait_state(PLAYER_LINK_CONNECTED, 2 * PATIENCE)) {
            fail("no link");
            return;
        }
        say("link-test: linked to \"%s\", caller %d",
                api->peer_name(0), api->is_caller());
        if (api->is_caller() != caller) {
            fail("is_caller");
            return;
        }
        if (!exchange() || !(caller ? pings() : echo()))
            return;
        if (caller) {
            while (api->send_waiting(0))
                sleep(1);
            api->disconnect();
        }
        if (!wait_state(PLAYER_LINK_IDLE, 10 * HZ) ||
            api->end_reason() != (caller ? PLAYER_LINK_END_LOCAL : PLAYER_LINK_END_PEER)) {
            fail("hang up");
            return;
        }
        if (caller)
            sleep(HZ / 2);      /* the other side polls too */
    }
    if (failed) {
        fail("calls that should get through");
        return;
    }
    api->close();
    say("link-test: PASS");
}
#endif /* HAVE_BT_LINK */
