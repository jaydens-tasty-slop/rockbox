/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The playback buffer (../buffering.c) with made-up files: songs are loaded,
 * played, sought in and closed as playback.c does and in odder orders, and
 * after each step every handle must have its own part of the ring and its
 * file's bytes.
 *
 * One thread stands in for all. The buffering thread runs when another waits
 * for it, and from its queue_wait() back to the test; while it reads a file,
 * the others get their turn from within read(). */
#include <errno.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <fcntl.h>
#include <limits.h>
#include <unistd.h>

/** What buffering.c takes from its headers **/
#define __CONFIG_H__                    /* buffering.h needs none of config.h */
#define LARK 1
#if CACHE_LINE == 32                    /* TS17, TS28 */
#define CONFIG_CPU LARK
#define ID3_SIZE 1864
#define INFO_SIZE 28
#else                                   /* YP3 */
#define CONFIG_CPU 2
#define ID3_SIZE 1264
#define INFO_SIZE 24
#define TARGET_AUDIO_BUFFER_CAP (64 * 1024)
#define TARGET_GUARD_BUFSIZE (24 * 1024)
#define TARGET_BUFFERING_KEEP_FD
#endif
#define HAVE_BUFFERED_ALBUMART
#define HAVE_JPEG
#define HAVE_LCD_COLOR
#define LCD_DEPTH 16
#define DEFAULT_STACK_SIZE 0x400
#include "config/ourplayers.h"
#include "linked_list.h"

#define STORAGE_WANTS_ALIGN
#define SHAREDBSS_ATTR
#define INIT_ATTR
#define NORETURN_ATTR __attribute__((noreturn))
#define MIN(a, b) ({ typeof(a) a_ = (a); typeof(b) b_ = (b); \
                     a_ < b_ ? a_ : (typeof(a))b_; })
#define MAX(a, b) ({ typeof(a) a_ = (a); typeof(b) b_ = (b); \
                     a_ > b_ ? a_ : (typeof(a))b_; })
#define ALIGN_DOWN(n, a) ((typeof(n))((uintptr_t)(n) / (a) * (a)))
#define ALIGN_UP(n, a) ALIGN_DOWN((n) + ((a) - 1), a)
#define SKIPBYTES(p, n) ((typeof(p))((char *)(p) + (n)))
#define alignof __alignof__
#define container_of(p, type, member) \
    ((type *)((char *)(p) - offsetof(type, member)))
#define STORAGE_PAD(x) ((x) + CACHE_LINE - 1)
#define STORAGE_OVERLAP(x) ((x) & (CACHE_LINE - 1))
#define STORAGE_ALIGN_BUFFER(start, size) ({ \
    uintptr_t from_ = ALIGN_UP((uintptr_t)(start), CACHE_LINE); \
    uintptr_t to_ = ALIGN_DOWN((uintptr_t)(start) + (size), CACHE_LINE); \
    (start) = (typeof(start))from_; \
    (size) = to_ > from_ ? to_ - from_ : 0; })

#define logf(...) ((void)0)
#define DEBUGF(...) ((void)0)
#define playback_diag_failed(path, why) ((void)0)
#define playback_diag_file_ahead(bytes) ((void)0)
#define playback_diag_file_wait(waiting) ((void)0)
#define audio_no_file_slot() ((void)0)
#define storage_sleep() ((void)0)
#define trigger_cpu_boost() ((void)0)
#define cancel_cpu_boost() ((void)0)

#define HZ 100
#define SYS_TIMEOUT 0x100
#define CREATE_THREAD_FROZEN 0
#define IF_PRIO(...)
#define IF_COP(...)
struct mutex { bool locked; };
struct event_queue { int unused; };
struct queue_sender_list { int unused; };
struct queue_event { long id; intptr_t data; };
#define queue_init(q, reg) ((void)(q))
#define queue_enable_queue_send(q, list, thread) ((void)(list), (void)(thread))
#define create_thread(f, stack, ...) ((void)(stack), 1u)
#define thread_thaw(id) ((void)0)
#define mutex_init(m) ((m)->locked = false)

struct mp3entry {
    char *own;          /* points into itself, as the tags' texts do */
    uint8_t bytes[ID3_SIZE - 4];
};
#define METADATA_CLOSE_FD_ON_EXIT 1

struct dim { short width, height; };
struct mp3_albumart { int type, size; off_t pos; };
struct bitmap { int width, height; unsigned char *data, *maskdata; };
struct bufopen_bitmap_data {
    struct dim *dim;
    struct mp3_albumart *embedded_albumart;
};
struct uint32_argb { uint32_t r, g, b, a; };
enum { FORMAT_NATIVE = 1, FORMAT_DITHER = 2, FORMAT_RESIZE = 4,
       FORMAT_KEEP_ASPECT = 8 };
#define BM_SIZE(w, h, format, remote) ((w) * (h) * 2)
#define JPEG_DECODE_OVERHEAD ((38 + 4) * 1024)      /* about: jpeg_load.c */

static void mutex_lock(struct mutex *m);
static void mutex_unlock(struct mutex *m);
static void queue_post(struct event_queue *q, long id, intptr_t data);
static intptr_t queue_send(struct event_queue *q, long id, intptr_t data);
static void queue_reply(struct event_queue *q, intptr_t value);
static bool queue_empty(struct event_queue *q);
static void queue_wait(struct event_queue *q, struct queue_event *ev);
static void queue_wait_w_tmo(struct event_queue *q, struct queue_event *ev,
                             int ticks);
static void other_threads(void);
static void waiting(void);
#define yield() other_threads()
#define sleep(ticks) waiting()

static int file_open(const char *path);
static ssize_t file_read(int fd, void *to, size_t size);
static off_t file_seek(int fd, off_t pos);
static void file_close(int fd);
static off_t ffilesize(int fd);
#define open(path, flags) file_open(path)
#define read file_read
#define lseek(fd, pos, whence) file_seek(fd, pos)
#define close file_close
static void get_metadata_ex(struct mp3entry *id3, int fd, const char *path,
                            int flags);
static void adjust_mp3entry(struct mp3entry *id3, void *to, const void *from);
static void copy_mp3entry(struct mp3entry *to, const struct mp3entry *from);
static int load_picture(struct bitmap *bm, int max_size);
#define clip_jpeg_fd(fd, type, size, bm, max, format, cformat) \
    ((void)(type), (void)(format), load_picture(bm, max))
#define read_jpeg_fd(fd, bm, max, format, cformat) load_picture(bm, max)
#define read_bmp_fd(fd, bm, max, format, cformat) load_picture(bm, max)

#include "../buffering.h"
#include "buffering.inc"
#undef open
#undef read
#undef lseek
#undef close
#undef sleep

/** The case that runs, and its failure **/
static uint32_t seed;
static unsigned case_number, step_number;
static bool random_case, tells;
static int ring_from;           /* the ring's place in a cache line */

static int any(unsigned below)
{
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return seed % below;
}

static void tell(const char *format, ...)
{
    va_list args;
    if (!tells)
        return;
    printf("%4u: ", step_number);
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    putchar('\n');
}

static void show_handles(void)
{
    int most = 40;
    printf("ring of %u, base %d\n", (unsigned)buffer_len, base_handle_id);
    for (struct memory_handle *h = HLIST_FIRST; h && most--;
         h = HLIST_NEXT(h)) {
        size_t at = ringbuf_offset(h);
        if (at + sizeof(*h) > buffer_len)
            break;
        printf("  at %u: id %d type %d pinned %d header %u data %u ridx %u "
               "widx %u, file %ld-%ld of %ld, pos %ld\n", (unsigned)at, h->id,
               (int)h->type, h->pinned, (unsigned)h->size, (unsigned)h->data,
               (unsigned)h->ridx, (unsigned)h->widx, (long)h->start,
               (long)h->end, (long)h->filesize, (long)h->pos);
    }
}

static void check(bool right, const char *what)
{
    if (right)
        return;
    printf("WRONG: %s (cache line %d, %s %u, step %u, ring from %d)\n", what,
           CACHE_LINE, random_case ? "CASE" : "ring", case_number, step_number,
           ring_from);
    show_handles();
    exit(1);
}

/** Files: pieces of the same noise **/
#define FILES 64
#define LARGEST 330000
static uint8_t noise[LARGEST + FILES * 1021];
static struct { off_t size, start; } files[FILES];
static struct { int file; off_t pos; } opened[16];
static bool card_errors;

static const uint8_t *bytes_of(int file)
{
    return &noise[file * 1021];
}

static int file_of(const char *path)    /* "/12/xxxx" */
{
    return atoi(path + 1);
}

static int file_open(const char *path)
{
    for (int fd = 0; fd < 16; fd++) {
        if (!opened[fd].file) {
            opened[fd].file = file_of(path) + 1;
            opened[fd].pos = 0;
            return fd;
        }
    }
    check(false, "files stay open");
    return -1;
}

static void file_close(int fd)
{
    check(opened[fd].file, "a closed file is closed");
    opened[fd].file = 0;
}

static off_t file_seek(int fd, off_t pos)
{
    return opened[fd].pos = pos;
}

static off_t ffilesize(int fd)
{
    return files[opened[fd].file - 1].size;
}

/** What must be true of the ring **/
static size_t from_to(size_t from, size_t to)
{
    return to >= from ? to - from : to + buffer_len - from;
}

/* The bytes of the file that a handle has; a tag that was cut off may go */
static size_t bytes_in(const struct memory_handle *h)
{
    return MIN(h->end, h->filesize) - h->start;
}

static void check_ring(void)
{
    size_t taken = 0;
    int count = 0, recent = 0;

    for (struct memory_handle *h = HLIST_FIRST; h; h = HLIST_NEXT(h)) {
        const size_t at = ringbuf_offset(h);
        check(at + sizeof(*h) <= buffer_len && at % 4 == 0, "a handle's place");
        check(++count <= num_handles, "the number of handles");
        const struct memory_handle *next = HLIST_NEXT(h) ?: HLIST_FIRST;
        size_t room = from_to(at, ringbuf_offset(next));
        if (next == h)
            room = buffer_len;
        taken += room;
        check(taken <= buffer_len, "the handles' order");
        check(h->size >= sizeof(*h) && at + h->size <= buffer_len &&
              h->size <= room, "a header's room");
        check(h->data < buffer_len && h->widx < buffer_len,
              "indexes in the ring");
        const size_t data = from_to(at, h->data);
        check(data >= h->size && data <= room, "data within the handle's part");
        check(h->end >= h->start && h->pos >= 0, "a handle's positions");
        check(data + bytes_in(h) <= room, "all data within the handle's part");
        check(ringbuf_add(h->data, (h->end - h->start) % buffer_len) == h->widx,
              "widx");
        /* else a seek is under way, and ridx can be anywhere */
        if (h->pos >= h->start && h->pos <= h->end)
            check(ringbuf_add(h->data, (h->pos - h->start) % buffer_len) ==
                  h->ridx, "ridx");
    }
    check(count == num_handles, "the number of handles");
    for (struct lld_node *m = mru_cache.head; m; m = m->next)
        check(++recent <= count, "the list of recent handles");
    check(recent == count, "the list of recent handles");
}

static void check_same(int id, size_t from, const uint8_t *wanted, size_t size)
{
    const size_t first = MIN(size, buffer_len - from);
    if (memcmp(ringbuf_ptr(from), wanted, first) ||
        memcmp(ringbuf_ptr(0), wanted + first, size - first)) {
        printf("handle %d: ", id);
        check(false, "a handle's bytes");
    }
}

static void check_bytes(void)
{
    for (struct memory_handle *h = HLIST_FIRST; h; h = HLIST_NEXT(h)) {
        const size_t size = bytes_in(h);
        size_t skip = 0;
        const uint8_t *wanted;
        if (h->type == TYPE_ID3) {
            const struct mp3entry *id3 = ringbuf_ptr(h->data);
            if (h->end < h->filesize)
                continue;
            check(id3->own == (char *)id3, "the tags' texts");
            skip = offsetof(struct mp3entry, bytes);
        } else if (h->type == TYPE_BITMAP) {
            const struct bitmap *bm = ringbuf_ptr(h->data);
            skip = sizeof(*bm);
            check(bm->data == (unsigned char *)(bm + 1), "the picture's place");
        }
        wanted = h->size > sizeof(*h) && h->type != TYPE_BITMAP ?
            bytes_of(file_of(h->path)) : noise;
        if (size > skip)
            check_same(h->id, ringbuf_add(h->data, skip),
                       wanted + h->start + skip, size - skip);
    }
}

/* Nothing but the handle that is read for may be where a read writes */
static void check_target(const void *to, size_t size)
{
    const size_t at = ringbuf_offset(to);
    check(at < buffer_len && at + size <= buffer_len, "a read in the ring");
    for (struct memory_handle *h = HLIST_FIRST; h; h = HLIST_NEXT(h)) {
        const size_t head = ringbuf_offset(h);
        check(from_to(at, head) >= size && from_to(head, at) >= h->size,
              "a read over a handle");
        check(!bytes_in(h) || (from_to(at, h->data) >= size &&
                               from_to(h->data, at) >= bytes_in(h)),
              "a read over a handle's data");
    }
}

static ssize_t file_read(int fd, void *to, size_t size)
{
    const int file = opened[fd].file - 1;
    const off_t pos = opened[fd].pos;

    check(file >= 0, "a read of a closed file");
    check_ring();
    check_target(to, size);
    for (int turns = any(6); turns > 0; turns--)
        other_threads();
    if (card_errors && any(40) == 0)
        return any(2) ? -1 : 0;
    if (pos >= files[file].size)
        return 0;
    size = MIN(size, (size_t)(files[file].size - pos));
    if (card_errors && any(20) == 0)
        size = 1 + any(size);
    memcpy(to, bytes_of(file) + pos, size);
    opened[fd].pos = pos + size;
    check_ring();
    return size;
}

static void get_metadata_ex(struct mp3entry *id3, int fd, const char *path,
                            int flags)
{
    other_threads();
    id3->own = (char *)id3;
    memcpy(id3->bytes, bytes_of(file_of(path)) +
           offsetof(struct mp3entry, bytes), sizeof(id3->bytes));
    if (flags & METADATA_CLOSE_FD_ON_EXIT)
        file_close(fd);
}

static void adjust_mp3entry(struct mp3entry *id3, void *to, const void *from)
{
    id3->own += (char *)to - (const char *)from;
}

static void copy_mp3entry(struct mp3entry *to, const struct mp3entry *from)
{
    *to = *from;
    to->own = (char *)to;
}

static int load_picture(struct bitmap *bm, int max_size)
{
    const int size = bm->width * bm->height * 2;
    check((unsigned char *)bm + sizeof(*bm) == bm->data, "the picture's place");
    check(size <= max_size, "a picture's room");
    memset(bm->data, 0xee, max_size - sizeof(*bm));     /* the decoder's own */
    if (any(6) == 0)
        return -1;
    memcpy(bm->data, noise + sizeof(*bm), size);
    return size;
}

/** The threads **/
static struct queue_event events[256];
static bool sent[256];          /* its sender waits for the reply */
static int event_count;
static jmp_buf back;            /* out of the buffering thread */
static bool in_thread, thread_filled, reply_due, replied, audio_posted;
static bool audio_busy, codec_busy;     /* in the midst of something */
static int idle_rounds;         /* how often it may wait in vain */
static intptr_t reply;
static bool rebuffer_wanted;

static void mutex_lock(struct mutex *m)
{
    check(!m->locked, "a thread that waits for its own lock");
    m->locked = true;
}

static void mutex_unlock(struct mutex *m)
{
    m->locked = false;
}

static void queue_post(struct event_queue *q, long id, intptr_t data)
{
    (void)q;
    check(event_count < 256, "the queue's length");
    sent[event_count] = false;
    events[event_count++] = (struct queue_event){ id, data };
}

static bool queue_empty(struct event_queue *q)
{
    (void)q;
    return event_count == 0;
}

static void queue_wait_w_tmo(struct event_queue *q, struct queue_event *ev,
                             int ticks)
{
    (void)q;
    if (!llist_mutex.locked)
        check_ring();
    if (thread_filled && ticks) {       /* it goes on filling, as it did */
        thread_filled = false;
        *ev = (struct queue_event){ Q_HANDLE_ADDED, 0 };
    } else if (event_count) {
        *ev = events[0];
        reply_due = sent[0];
        memmove(events, events + 1, --event_count * sizeof(events[0]));
        memmove(sent, sent + 1, event_count * sizeof(sent[0]));
    } else if (ticks && idle_rounds-- > 0) {
        *ev = (struct queue_event){ SYS_TIMEOUT, 0 };
    } else {
        thread_filled = ticks == 1;
        longjmp(back, 1);
    }
    if (ev->id == Q_CLOSE_HANDLE)
        audio_posted = false;
}

static void queue_wait(struct event_queue *q, struct queue_event *ev)
{
    thread_filled = false;
    queue_wait_w_tmo(q, ev, 0);
}

static void queue_reply(struct event_queue *q, intptr_t value)
{
    (void)q;
    if (reply_due) {
        reply = value;
        replied = true;
    }
    reply_due = false;
}

static void run_thread(int rounds)
{
    check(!in_thread, "the test runs the buffering thread within itself");
    in_thread = true;
    idle_rounds = rounds;
    if (!setjmp(back))
        buffering_thread();
    in_thread = false;
}

static intptr_t queue_send(struct event_queue *q, long id, intptr_t data)
{
    replied = false;
    queue_post(q, id, data);
    sent[event_count - 1] = true;
    run_thread(any(3));
    check(replied, "no reply");
    return reply;
}

void send_event(unsigned short id, void *data)
{
    if (id == BUFFER_EVENT_REBUFFER)
        rebuffer_wanted = true;
    else if (id == BUFFER_EVENT_FINISHED)
        check(buf_handle_remaining(*(int *)data) <= 0, "a finished handle");
}

/** Playback **/
#define SONGS 24
struct song {
    int info, id3, cue, cover, codec, audio;    /* handles; 0: none */
    int file, next;             /* what is loaded next */
    void *info_at;              /* it is pinned while its handles are closed */
    bool stripped;
} songs[SONGS];                 /* the first one plays */
static int song_count, next_file;
static bool extras;             /* cue sheets, covers and codecs too */
static size_t cue_size;
static struct dim cover_size;

static const char *path_of(int file)
{
    static char path[64];
    snprintf(path, sizeof(path), "/%d/%.*s", file, 14 + file % 9 * random_case -
             (file > 9), "abcdefghijklmnopqrstuvwxyz");
    return path;
}

static void start_song(void)
{
    struct song *s = &songs[0];
    const bool was_busy = audio_busy;

    buf_set_base_handle(s->audio);
    if (buf_handle_data_type(s->audio) == TYPE_ATOMIC_AUDIO)
        buf_pin_handle(s->audio, true);         /* the codec points to it */
    if (s->codec && in_thread)
        queue_post(&buffering_queue, Q_CLOSE_HANDLE, s->codec);
    else if (s->codec) {
        audio_busy = true;
        bufclose(s->codec);
        audio_busy = was_busy;
    }
    s->codec = 0;               /* it is loaded */
}

/* What can be read at once: half of what the playing song's data can have */
static size_t most_to_play(void)
{
    size_t others = 0;
    for (struct memory_handle *h = HLIST_FIRST; h; h = HLIST_NEXT(h)) {
        others += h->size + 2 * CACHE_LINE;
        if (h->id == songs[0].audio)
            break;
        others += h->filesize;
    }
    return others < buffer_len ? (buffer_len - others) / 2 : 0;
}

/* Loads the next handle of the last song, or begins another; false: no room */
static bool load_more(void)
{
    struct song *s = &songs[MAX(song_count, 1) - 1];
    int *to, got;

    if (!song_count || s->next == 6) {
        if (song_count == SONGS)
            return false;
        s = &songs[song_count];
        *s = (struct song){ .file = random_case ? next_file++ % FILES : 1 };
        got = bufalloc(noise, INFO_SIZE, TYPE_RAW_ATOMIC);
        if (got == ERR_BUFFER_FULL)
            return false;
        s->info = got;
        s->next = 1;
        song_count++;
        tell("song %d: info %d, file %d (%ld bytes from %ld)", song_count, got,
             s->file, (long)files[s->file].size, (long)files[s->file].start);
        return true;
    }
    const int what = s->next;
    const char *path = path_of(s->file);
    switch (what) {
    case 1:
        to = &s->id3;
#ifdef TARGET_BUFFERING_KEEP_FD
        int fd = file_open(path);
        got = bufopen(path, 0, TYPE_ID3, &fd);
        if (fd >= 0)
            file_close(fd);
#else
        got = bufopen(path, 0, TYPE_ID3, NULL);
#endif
        break;
    case 2:
        if (s->id3 && buf_handle_remaining(s->id3) > 0)
            return false;       /* its tags come first */
        to = &s->cue;
        if (!extras || any(3))
            goto none;
        got = bufalloc(noise, cue_size, TYPE_CUESHEET);
        break;
    case 3:
        to = &s->cover;
        if (!extras || any(2))
            goto none;
        got = bufopen(path, 0, TYPE_BITMAP, &(struct bufopen_bitmap_data){
                                                &cover_size, NULL });
        if (got == ERR_FILE_ERROR || got == ERR_BITMAP_TOO_LARGE)
            goto none;
        break;
    case 4:
        to = &s->codec;
        if (!extras || any(4))
            goto none;
        got = bufopen(path_of(any(8)), 0, TYPE_CODEC, NULL);
        break;
    default:
        to = &s->audio;
        if (extras && files[s->file].size < buffer_len / 3 && !any(4))
            got = bufopen(path, 0, TYPE_ATOMIC_AUDIO, &s->id3);
        else
            got = bufopen(path, files[s->file].start, TYPE_PACKET_AUDIO,
                          &s->id3);
        break;
    }
    if (got == ERR_BUFFER_FULL)
        return false;
    check(got > 0, "a handle for a file");
    tell("song %d: %s %d", song_count, (const char *[]){ "", "tags",
         "cue sheet", "cover", "codec", "audio" }[what], got);
    *to = got;
    if (to == &s->audio && song_count == 1)
        start_song();
none:
    s->next++;
    return true;
}

static void close_handle_of(int *handle)
{
    if (*handle > 0) {
        tell("close %d", *handle);
        bufclose(*handle);
        check(!buf_is_handle(*handle), "a closed handle is gone");
    }
    *handle = 0;
}

static void close_song(int n)
{
    struct song *s = &songs[n];
    int *handles[] = { &s->id3, &s->cue, &s->cover, &s->codec, &s->audio };
    void *info = NULL, *now = NULL;
    const bool was_busy = audio_busy;

    audio_busy = true;
    buf_pin_handle(s->info, true);
    check(bufgetdata(s->info, 4, &info) == 4, "a song's info");
    for (int i = 0; i < 5; i++)
        close_handle_of(handles[random_case && i && any(3) == 0 ? any(5) : i]);
    for (int i = 0; i < 5; i++)
        close_handle_of(handles[i]);
    bufgetdata(s->info, 4, &now);
    check(info == now, "a pinned handle stays in its place");
    close_handle_of(&s->info);
    memmove(s, s + 1, (--song_count - n) * sizeof(*s));
    if (n == 0 && song_count && songs[0].audio)
        start_song();
    audio_busy = was_busy;
}

static void audio_turn(void)
{
    if (rebuffer_wanted) {      /* a seek needs the later songs' room */
        rebuffer_wanted = false;
        tell("only the first song stays");
        while (song_count > 1)
            close_song(song_count - 1);
    }
    load_more();
}

/* A waiting reader: the other two threads run */
static void waiting(void)
{
    static int in_vain;
    static unsigned last;
    check(!in_thread, "the buffering thread waits for itself");
    if (last != step_number)
        in_vain = 0;
    last = step_number;
    check(++in_vain < 3000, "a reader waits for good");
    run_thread(2);
    if (!audio_busy)
        audio_turn();
}

/* From within the buffering thread: whoever doesn't wait for it. What would
 * wait only posts its message. */
static void other_threads(void)
{
    struct song *s = &songs[0];

    if (!in_thread || !random_case || llist_mutex.locked)
        return;
    if (!audio_busy && !audio_posted) {
        if (any(3) == 0)
            load_more();
        else if (song_count > 1 && any(12) == 0) {
            struct song *last = &songs[1 + any(song_count - 1)];
            int *h = any(2) ? &last->cover : &last->cue;
            if (*h) {
                tell("close %d while a read runs", *h);
                queue_post(&buffering_queue, Q_CLOSE_HANDLE, *h);
                audio_posted = true;
                *h = 0;
            }
        }
    }
    if (!codec_busy && song_count && s->audio) {
        struct memory_handle *h = find_handle(s->audio);
        if (h && any(4) == 0 && h->pos >= h->start && h->end > h->pos) {
            const off_t n = any(h->end - h->pos + 1);
            if (h->pos + n < h->end) {
                tell("play %ld bytes while a read runs", (long)n);
                bufadvance(s->audio, n);
            }
        } else if (h && !s->stripped && any(4) == 0) {
            const off_t size = MAX(h->pos, h->filesize - (off_t)any(400));
            tell("cut %d to %ld while a read runs", s->audio, (long)size);
            bufstripsize(s->audio, size);
            s->stripped = true;
        }
    }
}

/* The song that plays, SIZE bytes on at most; false: at its end */
static bool play(size_t size)
{
    static uint8_t copy[32 * 1024];
    const int id = songs[0].audio;
    const off_t pos = bufftell(id);
    void *data;
    ssize_t got;

    tell("play %u bytes from %ld", (unsigned)size, (long)pos);
    size = MIN(size, sizeof(copy));
    codec_busy = true;
    if (any(2)) {
        got = bufgetdata(id, size, &data);
    } else {
        got = bufread(id, size, copy);
        data = copy;
    }
    check(got >= 0 && got <= (ssize_t)size, "what a read gives");
    check(!memcmp(data, bytes_of(songs[0].file) + pos, got), "a song's bytes");
    check(bufadvance(id, got) == 0 && bufftell(id) == pos + got,
          "the place after a read");
    codec_busy = false;
    return got > 0;
}

/* No trace of the case before */
static void clear(void)
{
    random_case = false;
    event_count = song_count = step_number = 0;
    buffering_reset(NULL, 0);
    check(!HLIST_FIRST && !num_handles, "a reset leaves no handle");
    memset(opened, 0, sizeof(opened));
    event_count = 0;
    thread_filled = audio_busy = codec_busy = false;
    audio_posted = rebuffer_wanted = false;
}

static void begin(size_t ring)
{
    static char *memory;
    const size_t guard = GUARD_BUFSIZE;

    free(memory);
    /* exactly as much as the ring and its guard take: ASan sees the rest */
    memory = aligned_alloc(64, ALIGN_UP(ring_from + ring + guard, 64));
    check(buffering_reset(memory + ring_from, ring + guard), "a reset");
    buf_set_watermark(random_case ? any(ring) : 1);
}

/* Songs of one size, back to back, as a player loads them */
static void play_through(size_t ring, off_t size, off_t start)
{
    clear();
    extras = card_errors = tells = false;
    case_number = ring;
    seed = 1;
    files[1].size = size;
    files[1].start = start;
    begin(ring);
    for (int changes = 0; changes < 3; changes++) {
        for (int i = 0; i < 100 && (load_more() || i % 2 == 0); i++) {
            step_number++;
            run_thread(2);
            check_ring();
        }
        check_bytes();
        for (int i = 0; i < 6 && play(i < 3 ? 2048 : 8192); i++)
            step_number++;
        close_song(0);
        check_ring();
        check_bytes();
        while (!song_count || !songs[0].audio) {
            check(++step_number < 1000, "a song that never loads");
            load_more();
            run_thread(2);
        }
    }
}

static void random_step(void)
{
    struct song *s = &songs[0];
    const bool can_play = song_count && s->audio;

    switch (any(12)) {
    case 0: case 1: case 2:
        audio_turn();
        break;
    case 3: case 4:
        run_thread(1 + any(4));
        break;
    case 5: case 6: case 7:
        if (can_play)
            play(1 + any(MIN(1 + most_to_play(), 20000)));
        break;
    case 8:
        if (can_play) {
            const off_t size = buf_filesize(s->audio);
            off_t to = any(4) ? any(size + 1) :
                MIN(size, bufftell(s->audio) + (off_t)any(40000));
            tell("seek %d from %ld to %ld", s->audio,
                 (long)bufftell(s->audio), (long)to);
            codec_busy = true;
            const int error = bufseek(s->audio, to);
            codec_busy = false;
            /* a read error on the way cuts the file off */
            check(error == 0 && (bufftell(s->audio) == to ||
                  buf_filesize(s->audio) < size), "a seek");
        }
        break;
    case 9:
        if (can_play && !s->stripped) {
            const off_t size = MAX(bufftell(s->audio),
                                   buf_filesize(s->audio) - (off_t)any(400));
            tell("cut %d to %ld", s->audio, (long)size);
            bufstripsize(s->audio, size);
            s->stripped = true;
        }
        break;
    case 10:
        if (song_count > 1)
            close_song(any(3) ? 0 : any(song_count));
        break;
    default:
        if (song_count > 1 && any(3) == 0) {
            s = &songs[1 + any(song_count - 1)];
            audio_busy = true;
            close_handle_of((int *[]){ &s->cue, &s->cover, &s->codec }[any(3)]);
            audio_busy = false;
        } else if (song_count)
            buf_set_watermark(any(buffer_len));
    }
}

static void random_play(unsigned number)
{
    clear();
    random_case = true;
    case_number = number;
    seed = number * 2654435761u | 1;
    for (int i = 0; i < 8; i++)
        any(2);
    const size_t least = 3 * (ID3_SIZE + 200);
    size_t ring = ALIGN_UP(least + (any(4) ? any(48 * 1024) :
                                    any(300 * 1024)), CACHE_LINE);
    extras = any(2);
    card_errors = any(4) == 0;
    cue_size = 4 * (1 + any(ring / 40));
    cover_size.width = 8 + any(40);
    cover_size.height = 8 + any(ring > 60000 ? 100 : 20);
    for (int i = 0; i < FILES; i++) {
        files[i].size = any(3) ? 1 + any(ring / 2) : 1 + any(LARGEST);
        files[i].start = any(3) ? any(MIN(files[i].size, 4000)) : 0;
    }
    next_file = 0;
    if (!extras && any(2)) {    /* an early song's audio begins at the end */
        size_t at = 0;
        for (int i = any(4); i >= 0 || at < least; i--) {
            const int file = (next_file++) % FILES;
            const size_t header = ALIGN_UP(sizeof(struct memory_handle) +
                                           strlen(path_of(file)) + 1, 4);
            at = ALIGN_UP(at, 4) + sizeof(struct memory_handle) + INFO_SIZE;
            at += header + ID3_SIZE + header;
            if (i > 0 || at < least)
                at += STORAGE_PAD(files[file].size - files[file].start);
        }
        ring = ALIGN_DOWN(at, CACHE_LINE) + CACHE_LINE * any(3);
        next_file = 0;
    }
    ring_from = 4 * any(16);
    tells = getenv("CASE");
    begin(ring + (CACHE_LINE - ring_from % CACHE_LINE) % CACHE_LINE);
    tell("ring of %u from %d", (unsigned)buffer_len, ring_from);
    const int steps = 20 + any(100);
    while ((int)++step_number < steps) {
        random_step();
        check_ring();
        check_bytes();
    }
    ring_from = 0;
}

int main(int argument_count, char **arguments)
{
    const time_t end = time(NULL) +
        (argument_count > 1 ? atoi(arguments[1]) : 0);
    unsigned number = argument_count > 1 ? (unsigned)time(NULL) * 1000 : 1;

    setvbuf(stdout, NULL, _IOLBF, 0);
    seed = 1;
    for (size_t i = 0; i < sizeof(noise); i++)
        noise[i] = any(256);
    buffering_init();
    if (getenv("CASE")) {
        random_play(strtoul(getenv("CASE"), NULL, 10));
        return 0;
    }
    if (argument_count > 1) {
        const unsigned first = number;
        while (time(NULL) < end)
            random_play(number++);
        printf("cache line %d: %u random cases from %u on\n", CACHE_LINE,
               number - first, first);
        return 0;
    }
#if CACHE_LINE == 32
    /* four songs, the last one's header 8 bytes before the end */
    play_through(970272, 321036, 462);
    play_through(324832, 321036, 462);
    for (off_t size = 12164; size < 12164 + 32; size += 4)
        for (size_t ring = 16384; ring <= 40960; ring += 32)
            play_through(ring, size, 462);
#else
    for (size_t ring = 14000; ring <= 41000; ring += 4)
        play_through(ring, 12164, 462);
#endif
    while (number <= 4000)
        random_play(number++);
    printf("cache line %d: all well\n", CACHE_LINE);
    return 0;
}
