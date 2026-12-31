/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The diagnostic log, see playback_diag.h */
#include "config.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "playback_diag.h"
#include "audio.h"
#include "codecs.h"
#include "core_alloc.h"
#include "devlog.h"
#include "file.h"
#include "kernel.h"
#include "pcm.h"
#include "pcm_sink.h"
#include "rbpaths.h"
#include "settings.h"
#include "system.h"
#include "timefuncs.h"
#include "version.h"
#ifdef HAVE_BLUETOOTH
#include "bluetooth.h"
#endif
#ifdef YP3_SL6801
#include "board-yp3.h"
#define BOARD_NAME yp3_board_name(yp3_board())
#else
#define BOARD_NAME MODEL_NAME
#endif

#define OLD_FILE        ROCKBOX_DIR "/playback-diag.old.txt"
#define FILE_MAX        (64 * 1024) /* then it becomes OLD_FILE */
#define BUF_SIZE        512         /* lines not yet written: three or four */
#define PATH_TAIL       64          /* of a path, its last bytes */
#define REPORT_TICKS    (60 * HZ)   /* trouble is told at most this often */
/* The file buffer starts out empty: what it lacks counts from here on */
#define SETTLED_MS      2000
/* A wait for file data this long, over for no longer than RECENT, is why
 * the output ran dry: the PCM ring covers less than that */
#define LONG_WAIT       (HZ / 10)
#define RECENT          (HZ / 4)
/* An end this far before the length is not the file's end */
#define EARLY_MS        3000

extern struct codec_api ci;         /* codecs.c */

bool playback_diag_on;

static struct {
    int handle;                     /* core_alloc, 0 while off */
    size_t used;                    /* bytes of lines in it */
    unsigned lost;                  /* lines that did not fit */
    bool header;                    /* this session's header is written */
    bool card_failed;               /* no writes until playback stops */
    int sink;                       /* the output last told, -1: none */
    const struct mp3entry *playing; /* between its start and end lines */
    bool start_due;                 /* the start line waits for the size */
    unsigned long start_ms;         /* where it started (a resume) */
    uint8_t ending;                 /* enum playback_diag_end */
} diag;

/* Since the track's start or the last report. The PCM interrupt writes
 * the first group. */
static struct {
    unsigned dry_disk, dry_cpu;     /* ran dry mid-track, by cause */
    unsigned dry_change;            /* ... at a track change */
    long dry_ticks;                 /* silence, all of them */
    unsigned long first_ms, last_ms; /* where in the track */

    long wait_ticks;                /* the codec waited for file data */
    size_t low;                     /* fewest bytes ahead of it */
    long since;
} trouble;

/* The PCM ring ran dry at this tick */
static struct {
    volatile bool on;
    bool track_end, disk;
    long tick;
} dry;

/* The codec's last wait for file data */
static struct {
    volatile bool on;               /* it waits now */
    long tick;                      /* since, or until */
    long ticks;                     /* the last one's length */
} wait;

#ifdef HAVE_BLUETOOTH
static struct bt_media_health bt_last;  /* at trouble.since */
#endif

static struct mutex write_mutex;

/** Lines **/

static void add_line(const char *fmt, ...) ATTRIBUTE_PRINTF(1, 2);
static void add_line(const char *fmt, ...)
{
    if (!playback_diag_on || diag.card_failed)
        return;

#if CONFIG_RTC
    struct tm *tm = get_time();     /* may yield; nothing below does */
#endif
    char *buf = core_get_data(diag.handle);
    size_t n = diag.used;
#if CONFIG_RTC
    if (valid_time(tm))
        n += snprintf(buf + n, BUF_SIZE - n, "%02d:%02d:%02d ",
                      tm->tm_hour, tm->tm_min, tm->tm_sec);
    else
#endif
        n += snprintf(buf + n, BUF_SIZE - n, "+%lds ", current_tick / HZ);
    if (n < BUF_SIZE)
    {
        va_list ap;
        va_start(ap, fmt);
        n += vsnprintf(buf + n, BUF_SIZE - n, fmt, ap);
        va_end(ap);
    }
    if (n + 1 > BUF_SIZE)
    {
        diag.lost++;
        return;
    }
    buf[n++] = '\n';
    diag.used = n;
}

/* m:ss, for the two times a line may have */
struct time_text { char s[12]; };
static const char *mmss(struct time_text *t, unsigned long ms)
{
    snprintf(t->s, sizeof t->s, "%lu:%02lu", ms / 60000, ms / 1000 % 60);
    return t->s;
}

/* The end of a path, whole UTF-8 characters */
static const char *path_tail(const char *path)
{
    size_t len = strlen(path);
    if (len <= PATH_TAIL)
        return path;
    path += len - PATH_TAIL;
    while ((*path & 0xc0) == 0x80)
        path++;
    return path;
}

/** The file **/

static bool write_header(int fd, bool new_file)
{
    if (new_file)
        fdprintf(fd, "# Rockbox diagnostic log: the names and formats of the "
                 "files played, how each ended,\n# and trouble while playing. "
                 "It stays on this card unless you send it to someone.\n");
#if CONFIG_RTC
    struct tm *tm = get_time();
    if (valid_time(tm))
        fdprintf(fd, "# %04d-%02d-%02d ", tm->tm_year + 1900, tm->tm_mon + 1,
                 tm->tm_mday);
    else
#endif
        fdprintf(fd, "# ");
    return fdprintf(fd, "Rockbox %s, %s, theme %s, Bluetooth %s, EQ %s\n",
                    rbversion, BOARD_NAME, global_settings.wps_file,
#ifdef HAVE_BLUETOOTH
                    global_settings.bt_enabled ? "on" : "off",
#else
                    "none",
#endif
                    global_settings.eq_enabled ? "on" : "off") > 0;
}

/* Open the log to append to, a full one put aside first; < 0 on failure */
static int open_log(void)
{
    for (;;)
    {
        int fd = open(PLAYBACK_DIAG_FILE, O_WRONLY|O_CREAT|O_APPEND, 0666);
        if (fd < 0)
            return fd;
        off_t size = lseek(fd, 0, SEEK_END);
        if (size >= FILE_MAX)
        {
            close(fd);
            remove(OLD_FILE);
            if (rename(PLAYBACK_DIAG_FILE, OLD_FILE) < 0)
                return -1;
            continue;
        }
        if (size < 0 ||
            ((size == 0 || !diag.header) && !write_header(fd, size == 0)))
        {
            close(fd);
            return -1;
        }
        diag.header = true;
        return fd;
    }
}

static void flush(void)
{
    if (!playback_diag_on || !diag.used)
        return;

    mutex_lock(&write_mutex);
    size_t n = diag.used;           /* more may come while this writes */
    if (playback_diag_on && n)
    {
        bool ok = false;
        int fd = open_log();
        if (fd >= 0)
        {
            char *buf = core_get_data_pinned(diag.handle);
            ok = write(fd, buf, n) == (ssize_t)n;
            core_put_data_pinned(buf);
            if (ok && diag.lost)
            {
                fdprintf(fd, "(%u lines lost)\n", diag.lost);
                diag.lost = 0;
            }
            if (close(fd) < 0)
                ok = false;
        }
        /* a full or missing card: no more tries while this plays */
        diag.card_failed = !ok;

        char *buf = core_get_data(diag.handle);
        memmove(buf, buf + n, diag.used - n);
        diag.used -= n;
    }
    mutex_unlock(&write_mutex);
}

void playback_diag_stopped(void)
{
    flush();
    diag.card_failed = false;
}

/** Trouble **/

void playback_diag_pcm_starved(bool track_end)
{
    if (!playback_diag_on || dry.on)
        return;
    dry.tick = current_tick;
    dry.track_end = track_end;
    dry.disk = wait.on || (current_tick - wait.tick <= RECENT &&
                           wait.ticks >= LONG_WAIT);
    dry.on = true;
}

/* The output runs again, or was stopped after TICKS dry */
static void dry_count(long ticks)
{
    unsigned long ms = diag.playing ? diag.playing->elapsed : 0;
    if (!trouble.dry_ticks)
        trouble.first_ms = ms;
    trouble.last_ms = ms;
    trouble.dry_ticks += MAX(ticks, 1);
    if (dry.track_end)
        trouble.dry_change++;
    else if (dry.disk)
        trouble.dry_disk++;
    else
        trouble.dry_cpu++;
}

void playback_diag_pcm_fed(void)
{
    if (!dry.on)
        return;
    dry_count(current_tick - dry.tick);
    dry.on = false;
}

/* Playback stops the output after a playlist's last chunk and to remake its
 * buffer: dry until then is no fault. Mid-track for this long, it is: the
 * track hung until the user skipped it. */
void playback_diag_pcm_stopped(void)
{
    if (dry.on && !dry.track_end && current_tick - dry.tick >= HZ / 2)
        dry_count(current_tick - dry.tick);
    dry.on = false;
}

/* The codec plays, and the file buffer had time to fill */
static bool settled(void)
{
    return playback_diag_on && ci.id3 && ci.id3->elapsed >= SETTLED_MS;
}

void playback_diag_file_wait(bool waiting)
{
    if (!playback_diag_on)
        waiting = false;
    else if (!waiting && wait.on)
    {
        wait.ticks = current_tick - wait.tick;
        if (settled())
            trouble.wait_ticks += wait.ticks;
    }
    wait.tick = current_tick;
    wait.on = waiting;
}

void playback_diag_file_ahead(size_t bytes)
{
    if (settled() && bytes < trouble.low)
        trouble.low = bytes;
}

/* Start counting afresh */
static void trouble_reset(void)
{
    int irq = disable_irq_save();
    memset(&trouble, 0, sizeof trouble);
    restore_irq(irq);
    trouble.low = SIZE_MAX;
    trouble.since = current_tick;
#ifdef HAVE_BLUETOOTH
    if (!bt_media_health(&bt_last))
        memset(&bt_last, 0, sizeof bt_last);
#endif
}

/* One line for what went wrong since the last time, one more for the
 * Bluetooth link; nothing if all was well */
static void trouble_report(void)
{
    struct time_text from, to;
    if (trouble.dry_ticks)
    {
        char low[40] = "";
        if (trouble.low != SIZE_MAX)
            snprintf(low, sizeof low, ", its buffer down to %lu KB",
                     (unsigned long)trouble.low / 1024);
        add_line("  GAPS %s-%s: silent %ld ms; file late %u, codec slow %u, "
                 "next track late %u; waited %ld ms for the file%s",
                 mmss(&from, trouble.first_ms), mmss(&to, trouble.last_ms),
                 trouble.dry_ticks * (1000 / HZ), trouble.dry_disk,
                 trouble.dry_cpu, trouble.dry_change,
                 trouble.wait_ticks * (1000 / HZ), low);
    }
#ifdef HAVE_BLUETOOTH
    struct bt_media_health h;
    if (bt_media_health(&h))
    {
        /* the counts start over when Bluetooth is powered again */
        if (h.packets < bt_last.packets)
            memset(&bt_last, 0, sizeof bt_last);
        unsigned restarts = h.restarts - bt_last.restarts;
        unsigned downs = h.steps_down - bt_last.steps_down;
        if (restarts || downs)
            add_line("  BT LINK in the last %ld s: %u restarts, up to %u ms "
                     "behind, bitrate cut %u times to %u, now %u kbit/s, "
                     "%lu packets, waited %lu ms for the radio",
                     (current_tick - trouble.since) / HZ, restarts, h.behind_ms,
                     downs, h.low_kbps, h.kbps,
                     (unsigned long)(h.packets - bt_last.packets),
                     (unsigned long)(h.waits - bt_last.waits) * (1000 / HZ));
    }
#endif
    trouble_reset();
}

/* Tell the output when it changed */
static void check_output(void)
{
    int sink = pcm_current_sink();
    if (sink == diag.sink)
        return;
#ifdef HAVE_BLUETOOTH
    if (sink == PCM_SINK_BT)
    {
        struct bt_media_health h;
        if (!bt_media_health(&h) || !h.kbps)
            return;                 /* not set up yet */
        add_line("output: Bluetooth, SBC %s, bitpool up to %u, now %u kbit/s",
                 h.mode, h.max_bitpool, h.kbps);
    }
    else
#endif
        add_line("output: built-in");
    diag.sink = sink;
}

/** Tracks **/

/* The start line, once: with the file's size, or without (< 0) if the
 * track ends or has trouble before that is known */
static void tell_start(off_t filesize)
{
    if (!diag.start_due)
        return;
    diag.start_due = false;

    const struct mp3entry *id3 = diag.playing;
    struct time_text len, from;
    char more[80];
    size_t n = 0;
    more[0] = '\0';
    if (filesize >= 0)
        n = snprintf(more, sizeof more, " of %lu KB",
                     (unsigned long)filesize / 1024);
#ifdef HAVE_ALBUMART
    if (id3->has_embedded_albumart)
    {
        static const char *const types[] = { "?", "BMP", "PNG", "JPG" };
        n += snprintf(more + n, sizeof more - n, ", art %s %d KB",
                      types[id3->albumart.type & 3], id3->albumart.size / 1024);
    }
#endif
    if (diag.start_ms)
        snprintf(more + n, sizeof more - n, ", from %s",
                 mmss(&from, diag.start_ms));

    /* before the audio come tags, art, an MP4's index; what else the file
     * holds beyond the audio follows it */
    add_line("play %s %lu Hz %u kbit/s%s, %s, %lu KB of audio at %lu%s: %s",
             get_codec_string(id3->codectype), id3->frequency, id3->bitrate,
             id3->vbr ? " VBR" : "", mmss(&len, id3->length),
             id3->filesize / 1024,
             MAX(id3->first_frame_offset, id3->id3v2len) / 1024, more,
             path_tail(id3->path));
}

void playback_diag_track_loaded(off_t filesize)
{
    tell_start(filesize);
}

void playback_diag_track_start(const struct mp3entry *id3, off_t filesize)
{
    if (!playback_diag_on)
        return;
    diag.playing = id3;
    diag.start_ms = id3->elapsed;
    diag.ending = DIAG_END_NONE;
    trouble_reset();
    check_output();
    diag.start_due = true;
    if (filesize >= 0)
        tell_start(filesize);
}

void playback_diag_ending(enum playback_diag_end why)
{
    /* a codec error may stop playback, which is no other reason */
    if (diag.ending != DIAG_END_CODEC_ERROR)
        diag.ending = why;
}

void playback_diag_track_end(const struct mp3entry *id3)
{
    static const char *const reasons[] = {
        [DIAG_END_NONE]        = "ended",
        [DIAG_END_PLAYED]      = "played through",
        [DIAG_END_CODEC_ERROR] = "CODEC ERROR",
        [DIAG_END_SKIPPED]     = "skipped by the user",
        [DIAG_END_REPLACED]    = "another was started",
        [DIAG_END_STOPPED]     = "stopped",
    };
    if (!playback_diag_on || !diag.playing)
        return;

    struct time_text at, len;
    tell_start(-1);
    trouble_report();
    const char *why = reasons[diag.ending];
    if (diag.ending == DIAG_END_PLAYED &&
        id3->elapsed + EARLY_MS < id3->length)
        why = "ENDED EARLY";
    add_line("  %s at %s of %s", why, mmss(&at, id3->elapsed),
             mmss(&len, id3->length));
    diag.playing = NULL;
}

void playback_diag_failed(const char *path, const char *why)
{
    dev_log("track FAILED, %s: %s", why, path_tail(path));
    add_line("FAILED, %s: %s", why, path_tail(path));
}

void playback_diag_poll(void)
{
    if (!playback_diag_on)
        return;
    if (diag.playing)
    {
        check_output();
        if (current_tick - trouble.since >= REPORT_TICKS)
        {
            tell_start(-1);
            trouble_report();
        }
    }
    flush();
}

void playback_diag_enable(bool on)
{
    static bool ready;
    if (!ready)
    {
        mutex_init(&write_mutex);
        ready = true;
    }
    if (on == playback_diag_on)
        return;

    if (on)
    {
        int handle = core_alloc(BUF_SIZE);
        if (handle <= 0)
            return;
        memset(&diag, 0, sizeof diag);
        diag.handle = handle;
        diag.sink = -1;
        dry.on = false;
        playback_diag_on = true;
        /* the track that plays already */
        struct mp3entry *id3 = audio_current_track();
        if ((audio_status() & AUDIO_STATUS_PLAY) && id3 && id3->length)
        {
            playback_diag_track_start(id3, -1);
            tell_start(-1);
        }
    }
    else
    {
        flush();
        mutex_lock(&write_mutex);   /* another thread's write */
        playback_diag_on = false;
        diag.handle = core_free(diag.handle);
        mutex_unlock(&write_mutex);
    }
}
