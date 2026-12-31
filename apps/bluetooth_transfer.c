/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Files over Bluetooth (object push). Received (HAVE_BT_FILES): each
 * offer asks whether to take it (unless its sender is paired and
 * Auto-Accept Files from Paired Devices is on), then shows its progress
 * until it is in DOWNLOADS_DIR, cancelled or failed. A name already there gets " (1)",
 * " (2)"... before its extension. Taking a file stops playback, as USB
 * mode does: the stack receives into the memory that frees, and playback
 * does not start again on its own. Runs in the thread whose
 * default_event_handler() got SYS_BT_FILE_OFFER; offers that come
 * meanwhile follow one after the other. Sent (HAVE_BT_SEND): a file, or
 * every file in a folder and its folders (side by side: object push carries
 * no folders), from the file browser to a paired device. That stops playback
 * too, which goes on afterwards only if it was playing to a headset that
 * comes back (bluetooth_policy.c). */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "action.h"
#include "audio.h"
#include "backlight.h"
#include "bluetooth.h"
#include "bluetooth_policy.h"
#include "bluetooth_transfer.h"
#include "button.h"
#include "dir.h"
#include "file.h"
#include "kernel.h"
#include "lang.h"
#include "misc.h"
#include "pathfuncs.h"
#include "powermgmt.h"
#include "settings.h"
#include "splash.h"
#include "string-extra.h"
#include "yesno.h"

#define DOWNLOADS_DIR   "/Downloads"
#define ANSWER_TIMEOUT  (30 * HZ)   /* then No (the sender waits longer) */
#define CLASH_MAX       99          /* "name (99).ext": the last one tried */
#define PROGRESS_POLL   (HZ / 5)
#define RESULT_TIME     (2 * HZ)
#define SIZE_STR        16          /* output_dyn_value(): "1023 KiB" */
#define WALK_DEPTH      12          /* folder levels sent */

static void size_str(char *buf, uint32_t bytes)
{
    output_dyn_value(buf, SIZE_STR, bytes, byte_units, 4, true);
}

/* A file's name, bytes so far (of all), rate since the tick start and time
 * left */
static void show(const char *name, uint32_t bytes, uint32_t total, long start)
{
    char done[SIZE_STR], size[SIZE_STR], rate[SIZE_STR], line[48];
    long ticks = MAX(current_tick - start, 1);
    uint32_t bps = (uint64_t)bytes * HZ / ticks;
    int kib = bytes >> 10;

    size_str(done, bytes);
    size_str(rate, bps);
    if (total) {
        int left = bps ? (total - MIN(bytes, total)) / bps : 0;
        size_str(size, total);
        snprintf(line, sizeof line, str(LANG_BLUETOOTH_FILE_RATE), rate,
                 left / 60, left % 60);
        splash_progress(kib, MAX((int)(total >> 10), 1),
                        "%s\n%s / %s\n%s\n%s", name, done, size, line,
                        str(LANG_OFF_ABORT));
    } else {
        splash_progress(kib, kib + 1, "%s\n%s\n%s/s\n%s", name, done,
                        rate, str(LANG_OFF_ABORT));
    }
}

#ifdef HAVE_BT_FILES
static bool busy;               /* an offer or transfer is on screen */

/* A path in DOWNLOADS_DIR for name that nothing has yet */
static bool free_path(const char *name, char *path)
{
    const char *dot = strrchr(name, '.');
    int base = dot && dot != name ? (int)(dot - name) : (int)strlen(name);
    for (int n = 0; n <= CLASH_MAX; n++) {
        if (n)
            snprintf(path, MAX_PATH, DOWNLOADS_DIR "/%.*s (%d)%s", base,
                     name, n, name + base);
        else
            snprintf(path, MAX_PATH, DOWNLOADS_DIR "/%s", name);
        if (!file_exists(path) && !dir_exists(path))
            return true;
    }
    return false;
}

/* The screen lit for as long as an offer waits (unless the backlight is
 * set to Off), then the backlight timeout as set, counted again from now:
 * a yes/no takes no answer from a press on a dark screen (it only lights
 * it), and an offer waits longer than the backlight stays on. */
static void keep_lit(bool lit)
{
    if (global_settings.backlight_timeout >= 0)
        backlight_set_timeout(lit ? 0 : global_settings.backlight_timeout);
#if CONFIG_CHARGING
    if (global_settings.backlight_timeout_plugged >= 0)
        backlight_set_timeout_plugged(lit ? 0 :
                                      global_settings.backlight_timeout_plugged);
#endif
}

/* "Accept NAME (SIZE) from DEVICE?", and what Yes does to a song that plays:
 * No after ANSWER_TIMEOUT */
static bool ask(const struct bt_file *f)
{
    char accept[BT_FILE_NAME_MAX + 32], from[BT_NAME_MAX + 32];
    char size[SIZE_STR + 2], bytes[SIZE_STR];
    const char *lines[4];
    struct text_message message = { lines, 0 };

    snprintf(accept, sizeof accept, str(LANG_BLUETOOTH_FILE_ACCEPT),
             f->name);
    lines[message.nb_lines++] = accept;
    if (f->size) {
        size_str(bytes, f->size);
        snprintf(size, sizeof size, "(%s)", bytes);
        lines[message.nb_lines++] = size;
    }
    snprintf(from, sizeof from, str(LANG_BLUETOOTH_FILE_FROM), f->device);
    lines[message.nb_lines++] = from;
    if (audio_status())
        lines[message.nb_lines++] = str(LANG_BLUETOOTH_FILE_STOPS);
    keep_lit(true);
    bool yes = gui_syncyesno_run_w_tmo(ANSWER_TIMEOUT, YESNO_NO, NULL,
                                       &message, NULL, NULL) == YESNO_YES;
    keep_lit(false);            /* the progress screen starts lit */
    return yes;
}

/* The accepted file arriving, until it is in, cancelled or failed (the
 * stack may offer the next one meanwhile) */
static void receive(unsigned int id, const char *path)
{
    struct bt_file f;
    long start = current_tick;
    bool cancelled = false, known;

    splash_progress_set_delay(0);
    while ((known = bt_file_info(id, &f)) && f.state == BT_FILE_RECEIVING) {
        show(f.name, f.done, f.size, start);
        reset_poweroff_timer();
        int action = get_action(CONTEXT_STD, PROGRESS_POLL);
        if (action == ACTION_STD_CANCEL && !cancelled) {
            bt_file_cancel(id);
            cancelled = true;
        } else if (action != SYS_BT_PLAY) {     /* not into its memory */
            default_event_handler(action);
        }
    }
    if (known && f.state == BT_FILE_DONE && f.checked)
        splashf(RESULT_TIME, str(LANG_BLUETOOTH_FILE_SAVED), path);
    else if (known && f.state == BT_FILE_DONE)
        splash(RESULT_TIME, ID2P(LANG_BLUETOOTH_FILE_UNCHECKED));
    else
        splash(RESULT_TIME, cancelled ? ID2P(LANG_CANCEL) : ID2P(LANG_FAILED));
}

/* One offer: asked (unless a paired sender's files are taken as they
 * come), then received */
static void take(const struct bt_file *f)
{
    char path[MAX_PATH];
    if (!(global_settings.bt_auto_accept && f->paired) && !ask(f)) {
        bt_file_reject(f->id);
        return;
    }
    if ((dir_exists(DOWNLOADS_DIR) || mkdir(DOWNLOADS_DIR) == 0) &&
        free_path(f->name, path)) {
        struct bt_file now;     /* playback goes on if it is withdrawn */
        if (bt_file_info(f->id, &now) && now.state == BT_FILE_OFFERED)
            audio_hard_stop();  /* the stack receives into its memory */
        if (bt_file_accept(f->id, path)) {
            receive(f->id, path);
            return;
        }
    }
    bt_file_reject(f->id);
    splash(RESULT_TIME, ID2P(LANG_FAILED));
}

void bluetooth_file_event(void)
{
    struct bt_file f;
    if (busy)
        return;
    busy = true;
    while (bt_file_info(0, &f) && f.state == BT_FILE_OFFERED)
        take(&f);
    busy = false;
    button_queue_post(BUTTON_REDRAW, 0);    /* the screen under the splash */
}
#endif /* HAVE_BT_FILES */

#ifdef HAVE_BT_SEND
/* Poll the keys and events: true for Cancel, or USB, which had the disk */
static bool poll_cancel(int timeout)
{
    int action = get_action(CONTEXT_STD, timeout);
    reset_poweroff_timer();
    if (action == ACTION_STD_CANCEL)
        return true;
    return action != SYS_BT_PLAY &&         /* not into the send's memory */
           default_event_handler(action) == SYS_USB_CONNECTED;
}

/* The connection's state after such a poll */
static enum bt_push_state push_poll(struct bt_push *s, bool *cancelled)
{
    if (poll_cancel(PROGRESS_POLL) && !*cancelled) {
        bt_push_cancel();
        *cancelled = true;
    }
    bt_push_status(s);
    return s->state;
}

/* Send the file at path, named name on the screen: true once it is in */
static bool send_file(const char *path, const char *name, const char *device,
                      struct bt_push *s, bool *cancelled)
{
    unsigned int files = s->files;
    long start = current_tick;

    if (!bt_push_file(path)) {      /* the connection just went */
        bt_push_status(s);
        return false;
    }
    splash_progress_set_delay(0);
    for (bt_push_status(s); s->state != BT_PUSH_CLOSED && s->files == files;
         push_poll(s, cancelled)) {
        if (s->state == BT_PUSH_SENDING) {
            show(name, s->done, s->size, start);
        } else {
            char wait[BT_NAME_MAX + 48];
            snprintf(wait, sizeof wait, str(LANG_BLUETOOTH_SEND_WAITING),
                     device);
            splashf(0, "%s\n%s\n%s", name, wait, str(LANG_OFF_ABORT));
            start = current_tick;
        }
    }
    return s->files > files && s->result == BT_PUSH_OK;
}

/* A folder's files and its folders', depth first, with one folder open at
 * a time (few may be): a folder left for one of its own opens again after
 * it, past the entries it already gave. Folders deeper than WALK_DEPTH,
 * and paths longer than MAX_PATH, are passed over. */
struct walk {
    char path[MAX_PATH];        /* the folder walked; the file found */
    DIR *dir;                   /* path's, while open */
    int depth;                  /* -1 once done */
    uint16_t len[WALK_DEPTH];   /* path's length at each depth */
    uint16_t read[WALK_DEPTH];  /* entries read there */
};

static void walk_start(struct walk *w, const char *folder)
{
    w->len[0] = strlcpy(w->path, folder, sizeof w->path);
    w->read[0] = 0;
    w->depth = 0;
    w->dir = NULL;
}

static void walk_close(struct walk *w)
{
    if (w->dir)
        closedir(w->dir);
    w->dir = NULL;
}

/* The walk's next file into w->path; false once there is none, or on Cancel */
static bool walk_next(struct walk *w, bool *cancelled)
{
    while (w->depth >= 0) {
        yield();                /* folders in the cache read without a wait */
        if (*cancelled || (*cancelled = poll_cancel(TIMEOUT_NOBLOCK)))
            return false;
        int d = w->depth;
        struct dirent *e;

        w->path[w->len[d]] = '\0';
        if (!w->dir && (w->dir = opendir(w->path))) {
            for (int i = 0; i < w->read[d]; i++)
                readdir(w->dir);        /* past what it gave before */
        }
        e = w->dir ? readdir(w->dir) : NULL;
        if (!e) {               /* this folder done (or it did not open) */
            walk_close(w);
            w->depth--;
            continue;
        }
        w->read[d]++;
        size_t len = w->len[d] + 1 + strlen(e->d_name);
        if (is_dotdir_name(e->d_name) || len >= sizeof w->path)
            continue;
        w->path[w->len[d]] = '/';
        strcpy(w->path + w->len[d] + 1, e->d_name);
        if (!(dir_get_info(w->dir, e).attribute & ATTR_DIRECTORY))
            return true;
        if (d + 1 < WALK_DEPTH) {
            walk_close(w);
            w->depth = d + 1;
            w->len[d + 1] = len;
            w->read[d + 1] = 0;
        }
    }
    return false;
}

/* The files of folder: how many (count 0), or how many of the count could be
 * sent. One that is refused or does not read is passed over, but not the
 * first one refused: the receiver's user said no. */
static int send_folder(const char *folder, const char *device, int count,
                       struct bt_push *s, bool *cancelled)
{
    struct walk w;
    int n = 0, sent = 0;
    walk_start(&w, folder);
    while (walk_next(&w, cancelled)) {
        n++;
        if (count) {
            char name[128];
            snprintf(name, sizeof name, "%d/%d: %s", n, count,
                     strrchr(w.path, '/') + 1);
            if (send_file(w.path, name, device, s, cancelled))
                sent++;
            else if (s->state != BT_PUSH_READY ||
                     (!sent && (s->result == BT_PUSH_DECLINED || s->done)))
                break;
        }
    }
    walk_close(&w);
    return count ? sent : n;
}

/* How it ended: all sent, some passed over, else why not */
static void send_result(const struct bt_push *s, const char *device,
                        int sent, int count, bool cancelled, bool passed)
{
    static const uint16_t text[] = {
        [BT_PUSH_OK] = LANG_FAILED,
        [BT_PUSH_DECLINED] = LANG_BLUETOOTH_SEND_DECLINED,
        [BT_PUSH_CANCELLED] = LANG_CANCEL,
        [BT_PUSH_FAILED] = LANG_FAILED,
        [BT_PUSH_LOST] = LANG_BLUETOOTH_SEND_LOST,
        [BT_PUSH_UNREACHABLE] = LANG_BLUETOOTH_CONNECT_FAILED,
        [BT_PUSH_NO_SERVICE] = LANG_BLUETOOTH_SEND_NO_SERVICE,
        [BT_PUSH_NO_MEMORY] = LANG_BLUETOOTH_SEND_NO_MEMORY,
    };
    if (sent == count && count > 1)
        splashf(RESULT_TIME, str(LANG_BLUETOOTH_SEND_FILES_DONE), sent,
                device);
    else if (sent == count && s->checked)
        splashf(RESULT_TIME, str(LANG_BLUETOOTH_SEND_DONE), device);
    else if (sent && passed && !cancelled)
        splashf(RESULT_TIME, str(LANG_BLUETOOTH_SEND_SOME_DONE), sent, count,
                device);
    else if (sent < count)      /* some take the device's name */
        splashf(RESULT_TIME, str(cancelled ? LANG_CANCEL : text[s->result]),
                device);
    if (sent && !s->checked)
        splash(RESULT_TIME, ID2P(LANG_BLUETOOTH_SEND_UNCHECKED));
}

void bluetooth_send_to(const struct bt_device *dev, const char *path)
{
    char device[BT_NAME_MAX];
    struct bt_push s;
    bool folder = dir_exists(path), cancelled = false;
    int count = 1, sent = 0;

    if (dev->name[0])
        strlcpy(device, dev->name, sizeof device);
    else
        bt_addr_format(&dev->addr, device);
    if (folder) {
        splash(0, ID2P(LANG_WAIT));
        count = send_folder(path, device, 0, &s, &cancelled);
        if (!count || cancelled) {
            splash(RESULT_TIME, cancelled ? ID2P(LANG_CANCEL) :
                                ID2P(LANG_BLUETOOTH_SEND_EMPTY));
            return;
        }
    }
    bluetooth_send_begin();
    if (!bt_push_start(&dev->addr)) {
        splash(RESULT_TIME, ID2P(LANG_BLUETOOTH_SEND_BUSY));
        bluetooth_send_end();
        return;
    }
    do {
        splashf(0, "%s\n%s\n%s", str(LANG_BLUETOOTH_CONNECTING), device,
                str(LANG_OFF_ABORT));
    } while (push_poll(&s, &cancelled) == BT_PUSH_CONNECTING);
    if (s.state == BT_PUSH_READY && folder)
        sent = send_folder(path, device, count, &s, &cancelled);
    else if (s.state == BT_PUSH_READY)
        sent = send_file(path, strrchr(path, '/') + 1, device, &s, &cancelled);
    bool passed = s.state == BT_PUSH_READY;
    bt_push_end();
    while (s.state != BT_PUSH_CLOSED)       /* its memory comes back */
        push_poll(&s, &cancelled);
    send_result(&s, device, sent, count, cancelled, passed);
    bluetooth_send_end();
    button_queue_post(BUTTON_REDRAW, 0);    /* the screen under the splash */
}

void bluetooth_send(const char *path)
{
    struct bt_device dev;
    if (bt_status() == BT_STATUS_OFF) {
        splash(0, ID2P(LANG_BLUETOOTH_TURNING_ON));
        if (!bluetooth_set_power(true)) {
            splash(RESULT_TIME, ID2P(LANG_BLUETOOTH_UNAVAILABLE));
            return;
        }
        settings_save();
    }
    if (bluetooth_pick_device(&dev))
        bluetooth_send_to(&dev, path);
}
#endif /* HAVE_BT_SEND */
