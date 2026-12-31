/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Test of the player as a remote control (bt_remote.h): waits for a host
 * (or calls the last one), types, plays, moves the mouse, hangs up and is ready for the next one.
 * Players: "bt stack remote [call]" in the dev shell; the simulator:
 * $ROCKBOX_BT_TEST "on=2 remote[=call]", with `arb bt-peer host`, which checks
 * what arrives. Lines start with "remote-test:". */
#include "config.h"
#ifdef HAVE_BT_REMOTE
#include <stdio.h>
#include "system.h"
#include "kernel.h"
#include "bt_remote.h"
#include "dev_shell.h"
#ifdef HAVE_DEVLOG
#include "devlog.h"
#define say dev_log
#else
#define say(fmt, ...) fprintf(stderr, fmt "\n", ##__VA_ARGS__)
#endif

#define PATIENCE    (120 * HZ)
#define SETTLE      (2 * HZ)    /* the host reads the descriptor first */
#define DRAIN       (3 * HZ)    /* closing drops what still waits */
#define HOLD        (HZ / 10)
#define MOVES       200         /* 1 right, 2 up each, faster than sent */

static bool press(uint8_t key, uint16_t media)
{
    bool ok = media ? bt_remote_media(media) : bt_remote_key(0, key);
    sleep(HOLD);
    ok = (media ? bt_remote_media(0) : bt_remote_key(0, 0)) && ok;
    sleep(HOLD);
    return ok;
}

void bt_remote_test(bool call)
{
    static const uint8_t keys[] = {
        BT_REMOTE_KEY_PAGE_DOWN, BT_REMOTE_KEY_PAGE_UP, BT_REMOTE_KEY_B
    };
    static const uint16_t media[] = {
        BT_REMOTE_PLAY_PAUSE, BT_REMOTE_NEXT, BT_REMOTE_VOLUME_UP
    };
    bool ok = true;
    if (!bt_remote_open("Rockbox remote")) {
        say("remote-test: FAIL open");
        return;
    }
    struct bt_device host;
    if (call && (!bt_remote_hosts(&host, 1) || !bt_remote_connect(&host.addr)))
        say("remote-test: no host to call");
    for (long end = current_tick + PATIENCE;
         bt_remote_state() != BT_REMOTE_UP; sleep(HZ / 10))
        if (TIME_AFTER(current_tick, end)) {
            say("remote-test: FAIL no host (state %d)", bt_remote_state());
            bt_remote_close();
            return;
        }
    say("remote-test: connected");
    sleep(SETTLE);
    for (unsigned i = 0; i < ARRAYLEN(keys); i++)
        ok = press(keys[i], 0) && ok;
    for (unsigned i = 0; i < ARRAYLEN(media); i++)
        ok = press(0, media[i]) && ok;
    for (int i = 0; i < MOVES; i++) {
        ok = bt_remote_mouse(0, 1, -2, 0) && ok;
        if (i % 4 == 3)
            sleep(1);
    }
    ok = bt_remote_mouse(1, 0, 0, 0) && ok;
    ok = bt_remote_mouse(0, 0, 0, -1) && ok;
    sleep(DRAIN);
    ok = bt_remote_state() == BT_REMOTE_UP && ok;
    bt_remote_close();
    say("remote-test: %s, %d hosts paired", ok ? "PASS" : "FAIL send",
        bt_remote_hosts(&host, 1));
}
#endif /* HAVE_BT_REMOTE */
