/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Simulator-only Bluetooth test driver for yp3dev/bt_peer.py runs, set by
 * $ROCKBOX_BT_TEST (space separated words; unset: nothing happens):
 *   play=FILE      start playing FILE (simdisk path) 2 s after boot
 *   on=N           power Bluetooth on N s after boot (default 3)
 *   scan           then run an inquiry and list what it found
 *   connect=ADDR   then connect to ADDR (else wait for the sink to connect)
 *   off=N          power off N s after power-on
 *   hangup=N       disconnect N s after power-on, as the menu does, and connect
 *                  again 5 s later (with connect=)
 *   repeat=N       power cycles (with off=), default 1
 *   squeeze=N      hold N bytes of buflib from boot (to mimic the target's
 *                  tighter heap, e.g. a YP3_DEV build)
 *   vol=S:V        set the Rockbox volume to V (setting units) S s after
 *                  power-on (up to VOL_MAX of them, first round only)
 *   link=call|wait then link to another simulator (apps/dev_linktest.c)
 *   remote[=call]  then be a remote control (apps/dev_remotetest.c)
 *   discoverable=S then be discoverable for S s
 *   files=yes|no   answer each file offer's screen with Select or Left, a
 *                  second after the offer and each second until it is
 *                  answered (else it times out)
 *   autoaccept=on|off  the setting Auto-Accept Files from Paired Devices
 *   once=S         with files=: one press only, S s after the offer
 *   backlight=S    the backlight goes off S s after a key, from power-on
 *                  (the driver's timeout, not the setting, which the apps
 *                  restore after an offer): offers come on a dark screen
 *   cancel=N       press Left once N bytes of a file are in (cancel it)
 *   shutdown=N     shut the player down once N bytes of a file are in
 *   send=ADDR>PATH send PATH (a file, or a folder's files) to ADDR as Send
 *                  via Bluetooth does once a device is picked: at once, or
 *                  with connect= SEND_DELAY after that is up (and with
 *                  play= routed to it)
 *   senddelay=N    ...N s after power-on (no connect=)
 *   sendcancel=N   press Left once N bytes of a file went (0: at once,
 *                  as a folder is counted)
 *   sendusb=N      plug USB in then, for 3 s
 *   sendoff=N      switch Bluetooth off then
 *   shots          a screendump (simdisk/dump*.bmp) each time the buttons
 *                  held go back to none: the screen after each press
 * Power and audio routing go through apps/bluetooth_policy.c. Progress lines,
 * with free buflib (available / largest block), start with "bt-test:"; they
 * go to stderr, unbuffered and in order with the stack's own lines. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "audio.h"
#include "bluetooth.h"
#include "bluetooth_policy.h"
#include "button.h"
#include "core_alloc.h"
#include "kernel.h"
#include "misc.h"
#include "pcm.h"
#include "pcm_sink.h"
#include "playlist.h"
#include "settings.h"
#include "sim_tasks.h"
#include "string-extra.h"
#include "dev_shell.h"
#ifdef HAVE_BT_TRANSFER
#include <SDL.h>
#include "backlight.h"
#include "bluetooth_transfer.h"
#include "powermgmt.h"
#endif

#define POLL        (HZ / 10)
#define SCAN_POLLS  150             /* wait for a scan: 15 s of POLL */
#define SCAN_MAX    8               /* scan results listed */
#define PAIRED_MAX  4               /* paired devices listed */
#define PLAY_DELAY  (2 * HZ)        /* play= starts this long after boot */
#define OFF_PAUSE   (2 * HZ)        /* between power off and the next round */
/* watch() logs audio status and sink as one value: sink << SINK_SHIFT */
#define SINK_SHIFT  4
#define AUDIO_MASK  ((1 << SINK_SHIFT) - 1)
#define VOL_MAX     4               /* vol= words */

static char play_path[MAX_PATH];
static bt_addr_t connect_addr;
static bool do_connect, do_scan, shots;
#ifdef HAVE_BT_LINK
static bool do_link, link_call;
#endif
#ifdef HAVE_BT_REMOTE
static bool do_remote, remote_call;
#endif
static int on_secs = 3, off_secs, hangup_secs, repeat = 1, squeeze;
static struct { int secs, volume; } vols[VOL_MAX];
static int nvols;
static long test_stack[DEFAULT_STACK_SIZE / sizeof(long)];

/* Progress line with the free buflib space */
static void say(const char *what)
{
    fprintf(stderr, "bt-test: %s; buflib free %lu, largest %lu\n", what,
            (unsigned long)core_available(), (unsigned long)core_allocatable());
}

/* Play path as a one-track playlist in its directory */
static void play(const char *path)
{
    char dir[MAX_PATH];
    const char *slash = strrchr(path, '/');
    size_t n = slash && slash != path ? (size_t)(slash - path) : 1;
    memcpy(dir, path, n);
    dir[n] = '\0';
    if (playlist_create(dir, NULL) >= 0 &&
        playlist_insert_track(NULL, path, PLAYLIST_INSERT_LAST, false, true) >= 0)
        playlist_start(0, 0, 0);
    else
        fprintf(stderr, "bt-test: cannot play %s\n", path);
}

/* Inquiry, then list what it found */
static void scan(void)
{
    struct bt_device found[SCAN_MAX];
    if (!bt_scan(true))
        return;
    for (int i = 0; i < SCAN_POLLS && bt_scanning(); i++)
        sleep(POLL);
    int n = bt_scan_results(found, SCAN_MAX);
    fprintf(stderr, "bt-test: scan done, %d found\n", n);
    for (int i = 0; i < n; i++) {
        char addr[BT_ADDR_STR];
        bt_addr_format(&found[i].addr, addr);
        fprintf(stderr, "bt-test: found %s \"%s\"\n", addr, found[i].name);
    }
}

#ifdef HAVE_BT_TRANSFER
#define KEY_HOLD    (HZ / 10)

/* A key pressed and released, as if on the keyboard */
static void press(SDL_Keycode key)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = key;
    SDL_PushEvent(&e);
    sleep(KEY_HOLD);
    e.type = SDL_KEYUP;
    SDL_PushEvent(&e);
}
#endif

#ifdef HAVE_BT_SEND
#define SEND_DELAY  (3 * HZ)
static struct bt_device send_dev;   /* send=: the device, */
static char send_path[MAX_PATH];    /* ...and what goes to it */
static int send_delay;              /* senddelay=: seconds */
static long send_break_at = -1;     /* bytes; then: */
static char send_break;             /* 'c'ancel, 'u'sb or 'o'ff */
static volatile bool sending;

/* Post the send once it is due; then log each change of its state, last
 * result and files ended, and break in (sendcancel=, sendusb=, sendoff=) */
static void watch_push(void)
{
    static const char *const states[] = {
        "connecting", "ready", "offered", "sending", "ending", "none"
    };
    static const char *const results[] = {
        "ok", "declined", "cancelled", "failed", "lost", "unreachable",
        "noservice", "nomemory"
    };
    static char last[64];
    static bool posted;
    static long due;
    struct bt_push s;
    char line[64];

    if (!posted && send_path[0]) {
        bool up = !do_connect || (bt_status() >= BT_STATUS_CONNECTED &&
                  (!play_path[0] || pcm_current_sink() == PCM_SINK_BT));
        if (!up)
            due = 0;
        else if (!due)
            due = current_tick + (do_connect ? SEND_DELAY : send_delay * HZ + 1);
        if (!due || TIME_BEFORE(current_tick, due))
            return;
        posted = true;
        button_queue_post(SYS_BT_SIM_SEND, 0);
    }
    bt_push_status(&s);
    snprintf(line, sizeof line, "%s %s %u", states[s.state],
             results[s.result], s.files);
    if (posted && strcmp(line, last)) {
        strcpy(last, line);
        fprintf(stderr, "bt-test: push %s %lu/%lu\n", line,
                (unsigned long)s.done, (unsigned long)s.size);
    }
    if (sending && send_break_at >= 0 &&
        s.done >= (unsigned long)send_break_at) {
        send_break_at = -1;
        fprintf(stderr, "bt-test: push break (%c) at %lu\n", send_break,
                (unsigned long)s.done);
        if (send_break == 'c') {
            press(SDLK_LEFT);
        } else if (send_break == 'u') {
            sim_trigger_usb(true);
            sleep(3 * HZ);
            sim_trigger_usb(false);
        } else {
            bluetooth_set_power(false);
        }
    }
}

void bt_simtest_send(void)
{
    fprintf(stderr, "bt-test: send %s started\n", send_path);
    sending = true;
    bluetooth_send_to(&send_dev, send_path);
    sending = false;
    fprintf(stderr, "bt-test: send %s ended\n", send_path);
}

/* A send= word's value: ADDR>PATH */
static void set_send(char *v)
{
    char *gt = strchr(v, '>');
    if (!gt)
        return;
    *gt = '\0';
    if (bt_addr_parse(v, &send_dev.addr))
        strlcpy(send_path, gt + 1, sizeof send_path);
}
#endif

#ifdef HAVE_BT_FILES
#define ANSWER_WAIT HZ              /* files=: between presses, */
#define AUTO_WAIT   (3 * HZ)        /* with autoaccept=on after the last result */
static int discoverable;
static int auto_accept = -1;         /* autoaccept=: -1: as set */
static SDL_Keycode file_answer;     /* files=: SDLK_RETURN or SDLK_LEFT */
static int answer_once;             /* once=: seconds, 0: off */
static int backlight = -1;          /* backlight=: seconds, -1: as set */
static long cancel_at = -1;         /* cancel=: bytes */
static long shutdown_at = -1;       /* shutdown=: bytes */

/* Log a change of the file offered or arriving, each one followed to its
 * end (as the apps do) though the next may be offered first; answer the
 * offer (files=) until it is answered (its screen may come after
 * another's result), cancel the file (cancel=) or shut down (shutdown=) */
static void watch_file(void)
{
    static const char *const names[] = {
        "offered", "receiving", "done", "failed"
    };
    static unsigned int last_id;
    static int last_state = -1;
    static long answer_at;
    static bool cancelled;
    struct bt_file f;

    if (!(last_state >= 0 && last_state <= BT_FILE_RECEIVING &&
          bt_file_info(last_id, &f)) && !bt_file_info(0, &f))
        return;
    if (f.id != last_id || (int)f.state != last_state) {
        fprintf(stderr, "bt-test: file %u %s %lu/%lu %s\n", f.id,
                names[f.state], (unsigned long)f.done, (unsigned long)f.size,
                f.name);
        answer_at = f.state == BT_FILE_OFFERED && file_answer ?
                    current_tick + (answer_once ? answer_once * HZ :
                                    auto_accept > 0 ? AUTO_WAIT :
                                    ANSWER_WAIT) : 0;
        last_id = f.id;
        last_state = f.state;
        cancelled = false;
    }
    if (answer_at && !TIME_BEFORE(current_tick, answer_at)) {
        /* again until the screen is up, unless once= */
        answer_at = answer_once ? 0 : current_tick + ANSWER_WAIT;
        fprintf(stderr, "bt-test: file %u key\n", f.id);
        press(file_answer);
    }
    if (f.state == BT_FILE_RECEIVING && cancel_at >= 0 && !cancelled &&
        f.done >= (unsigned long)cancel_at) {
        cancelled = true;
        fprintf(stderr, "bt-test: file %u cancel at %lu\n", f.id,
                (unsigned long)f.done);
        press(SDLK_LEFT);
    }
    if (f.state == BT_FILE_RECEIVING && shutdown_at >= 0 &&
        f.done >= (unsigned long)shutdown_at) {
        shutdown_at = -1;
        fprintf(stderr, "bt-test: file %u shutdown at %lu\n", f.id,
                (unsigned long)f.done);
        sys_poweroff();
    }
}

#endif

/* Log each change of Bluetooth status, audio status, sink, volume,
 * headset battery, buttons held or pairing code until the tick until (0:
 * forever); apply the vol= words due by then (counted from the tick on) */
static void watch(long until, long on)
{
    int last = -1, last_audio = -1, last_vol = INT_MIN, next_vol = 0;
    int last_battery = -1, last_buttons = 0;
    char code[BT_CODE_MAX], last_code[BT_CODE_MAX] = "";
    while (!until || TIME_BEFORE(current_tick, until)) {
        sleep(POLL);
#ifdef HAVE_BT_FILES
        watch_file();
#endif
#ifdef HAVE_BT_SEND
        watch_push();
#endif
        if (button_status() != last_buttons) {
            last_buttons = button_status();
            fprintf(stderr, "bt-test: buttons %04x\n", last_buttons);
            if (shots && !last_buttons)
                sim_trigger_screendump();
        }
        if (bt_pairing_code(code) && strcmp(code, last_code)) {
            strcpy(last_code, code);
            fprintf(stderr, "bt-test: pairing code %s\n", code);
        }
        if (on && next_vol < nvols &&
            !TIME_BEFORE(current_tick, on + vols[next_vol].secs * HZ)) {
            fprintf(stderr, "bt-test: volume %d\n", vols[next_vol].volume);
            global_status.volume = vols[next_vol++].volume;
            setvol();
        }
        int st = bt_status();
        int as = audio_status() | pcm_current_sink() << SINK_SHIFT;
        if (global_status.volume != last_vol && last_vol != INT_MIN)
            fprintf(stderr, "bt-test: volume now %d\n", global_status.volume);
        last_vol = global_status.volume;
        if (bt_battery() != last_battery) {
            last_battery = bt_battery();
            fprintf(stderr, "bt-test: headset battery %d\n", last_battery);
        }
        if (st != last || as != last_audio) {
            struct bt_device dev;
            char line[128], addr[BT_ADDR_STR] = "-";
            bool conn = bt_connected_device(&dev);
            if (conn)
                bt_addr_format(&dev.addr, addr);
            snprintf(line, sizeof line, "status %d, audio %d, sink %s, device %s \"%s\"",
                     st, as & AUDIO_MASK, as >> SINK_SHIFT ? "bt" : "builtin",
                     addr, conn ? dev.name : "");
            say(line);
            last = st;
            last_audio = as;
        }
    }
}

/* The $ROCKBOX_BT_TEST sequence: squeeze, play, then repeat power on,
 * scan/connect, watch, list paired devices, power off */
static void test_thread(void)
{
    long boot = current_tick;
    if (squeeze > 0) {
        int h = core_alloc(squeeze);
        if (h > 0)
            core_pin(h);
        say(h > 0 ? "squeezed" : "squeeze failed");
    }
    if (play_path[0]) {
        sleep(PLAY_DELAY);
        play(play_path);
        sleep(HZ);
        say("playing");
    }
    for (int round = 0; round < repeat; round++) {
        long at = boot + on_secs * HZ;
        if (TIME_BEFORE(current_tick, at))
            sleep(at - current_tick);
        say("powering on");
        if (!bluetooth_set_power(true)) {
            say("power on FAILED");
            return;
        }
        say("power on ok");
        if (do_scan)
            scan();
#ifdef HAVE_BT_REMOTE
        if (do_remote) {
            bt_remote_test(remote_call);
            bluetooth_set_power(false);
            return;
        }
#endif
#ifdef HAVE_BT_LINK
        if (do_link) {
            bt_link_test(link_call);
            bluetooth_set_power(false);
            return;
        }
#endif
#ifdef HAVE_BT_FILES
        if (auto_accept >= 0)           /* after the settings are loaded */
            global_settings.bt_auto_accept = auto_accept;
        if (backlight >= 0 && !round) {
            backlight_set_timeout(backlight);
#if CONFIG_CHARGING
            backlight_set_timeout_plugged(backlight);
#endif
        }
        if (discoverable && bt_discoverable(discoverable))
            say("discoverable");
#endif
        if (do_connect)
            bt_connect(&connect_addr);
        long on = current_tick;
        if (hangup_secs) {
            watch(on + hangup_secs * HZ, round ? 0 : on);
            bt_disconnect();
            say("hung up");
            watch(current_tick + 5 * HZ, 0);
            say("5 s later");
            if (do_connect)
                bt_connect(&connect_addr);
        }
        watch(off_secs ? on + off_secs * HZ : 0, round ? 0 : on);

        struct bt_device paired[PAIRED_MAX];
        int n = bt_paired_devices(paired, PAIRED_MAX);
        for (int i = 0; i < n; i++) {
            char addr[BT_ADDR_STR];
            bt_addr_format(&paired[i].addr, addr);
            fprintf(stderr, "bt-test: paired %s \"%s\"\n", addr, paired[i].name);
        }
        bluetooth_set_power(false);
        say("power off");
        sleep(OFF_PAUSE);
        boot = current_tick - on_secs * HZ;
    }
}

/* The value of word w if it is "name=value" (name includes the '='),
 * else NULL */
static const char *opt(const char *w, const char *name)
{
    size_t n = strlen(name);
    return strncmp(w, name, n) ? NULL : w + n;
}

/* Parse $ROCKBOX_BT_TEST and start the test thread (nothing if unset) */
void bt_simtest_init(void)
{
    static char cfg[256];
    const char *env = getenv("ROCKBOX_BT_TEST");
    const char *v;
    if (!env)
        return;
    strncpy(cfg, env, sizeof cfg - 1);
    for (char *w = strtok(cfg, " "); w; w = strtok(NULL, " ")) {
        if ((v = opt(w, "connect=")))
            do_connect = bt_addr_parse(v, &connect_addr);
        else if ((v = opt(w, "play=")))
            strncpy(play_path, v, sizeof play_path - 1);
        else if ((v = opt(w, "on=")))
            on_secs = atoi(v);
        else if ((v = opt(w, "off=")))
            off_secs = atoi(v);
        else if ((v = opt(w, "hangup=")))
            hangup_secs = atoi(v);
        else if ((v = opt(w, "repeat=")))
            repeat = atoi(v);
        else if ((v = opt(w, "squeeze=")))
            squeeze = atoi(v);
        else if ((v = opt(w, "vol=")) && nvols < VOL_MAX &&
                 sscanf(v, "%d:%d", &vols[nvols].secs, &vols[nvols].volume) == 2)
            nvols++;
#ifdef HAVE_BT_LINK
        else if ((v = opt(w, "link="))) {
            do_link = true;
            link_call = !strcmp(v, "call");
        }
#endif
#ifdef HAVE_BT_REMOTE
        else if (!strncmp(w, "remote", 6)) {
            do_remote = true;
            remote_call = !strcmp(w + 6, "=call");
        }
#endif
        else if (!strcmp(w, "scan"))
            do_scan = true;
#ifdef HAVE_BT_SEND
        else if ((v = opt(w, "senddelay=")))
            send_delay = atoi(v);
        else if ((v = opt(w, "sendcancel=")) || (v = opt(w, "sendusb=")) ||
                 (v = opt(w, "sendoff="))) {
            send_break_at = atol(v);
            send_break = w[strlen("send")];
        }
        else if (opt(w, "send="))
            set_send(w + strlen("send="));
#endif
#ifdef HAVE_BT_FILES
        else if ((v = opt(w, "discoverable=")))
            discoverable = atoi(v);
        else if ((v = opt(w, "files=")))
            file_answer = !strcmp(v, "yes") ? SDLK_RETURN : SDLK_LEFT;
        else if ((v = opt(w, "autoaccept=")))
            auto_accept = !strcmp(v, "on");
        else if ((v = opt(w, "once=")))
            answer_once = atoi(v);
        else if ((v = opt(w, "backlight=")))
            backlight = atoi(v);
        else if ((v = opt(w, "cancel=")))
            cancel_at = atol(v);
        else if ((v = opt(w, "shutdown=")))
            shutdown_at = atol(v);
#endif
        else if (!strcmp(w, "shots"))
            shots = true;
    }
    create_thread(test_thread, test_stack, sizeof test_stack, 0, "bt test"
                  IF_PRIO(, PRIORITY_BACKGROUND) IF_COP(, CPU));
}
