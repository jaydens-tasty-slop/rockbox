/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

#include <stdio.h>
#include <errno.h>
#include "string-extra.h"
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "file.h"
#include "dir.h"
#include "crc32.h"
#include "core_alloc.h"
#include "audio.h"
#include "albumart.h"
#include "albumart_cache.h"
#include "appevents.h"
#include "jpeg_load.h"
#include "metadata.h"
#include "misc.h"
#include "mv.h"
#include "pcm.h"
#include "pcm_sink.h"
#ifdef ALBUMART_CACHE_PACED
#include "pcmbuf.h"
#endif
#include "playback.h"
#include "playlist.h"
#include "resize.h"
#include "row_code.h"
#include "screen_access.h"
#include "settings.h"
#include "tagcache.h"
#include "wps.h"
#ifdef HAVE_RADIO_COVERS
#include "radio.h"
#include "rbpaths.h"
#endif
#include "gui/skin_engine/skin_engine.h"
#include "gui/skin_engine/wps_internals.h"
#ifdef HAVE_DEVLOG
#include "devlog.h"
#else
#include "debug.h"
#define dev_log(fmt, ...) DEBUGF(fmt "\n", ##__VA_ARGS__)
#endif

#if LCD_DEPTH != 16 || LCD_STRIDEFORMAT == VERTICAL_STRIDE
#error "the album art cache holds rows of 16 bit pixels"
#endif
#if LCD_WIDTH > 255 || LCD_HEIGHT > 32767
#error "struct file_header is too small for the sizes"
#endif

/* COVERS_DIR/<key>: struct file_header, then the rows in the framebuffer's
 * format. The key is a CRC of the size wanted and of what tells the picture
 * from others (find_source()). */
#define COVERS_DIR  ROCKBOX_DIR "/covers"
#define TEMP_FILE   COVERS_DIR "/new"       /* renamed when complete */
#define COVER_PATH_MAX 32

struct file_header {
    uint8_t magic;
#if LCD_HEIGHT > 255
    uint8_t width;
    uint16_t height : 15;
    uint16_t bottom_up : 1;
#else
    uint8_t width, height;
    uint8_t bottom_up;
#endif
};
#define FILE_MAGIC  0xc2

/* From a track's start to the lookup of its cover over Bluetooth: the codec's
 * start and the buffers need the card first, or the stream runs dry */
#define SETTLE_TIME     (3 * HZ)
#ifdef ALBUMART_CACHE_PACED
/* The longest a step of a lookup waits for the sound buffer, and all of them
 * together: a codec that barely keeps up never fills it, and the cover still
 * has to come */
#define PACE_TIME       HZ
#define PACE_TIME_ALL   (10 * HZ)
#endif
/* Card space the cache leaves free, in KiB: settings need some */
#define MIN_CARD_FREE   (8 * 1024)
/* Heap left free beside a decode: menus over Now Playing need ~4.5 KiB */
#define HEAP_MARGIN     (8 * 1024)
/* The most a decode takes: a source just short of twice the screen's width */
#ifdef ALBUMART_CACHE_OWN_MEMORY
#define DECODE_MAX      (LCD_WIDTH * 192)
#else
#define DECODE_MAX      (24 * 1024)
#endif

/* Where a picture is: a file of its own, or part of a track */
struct source {
    struct dim dim;         /* the size wanted */
    uint32_t key;
    int type;               /* enum mp3_aa_type and flags; 0: a file */
    int pos, size;
    char path[MAX_PATH];
};

enum cover_state {
    COVER_NONE = 0,
    COVER_DECODING,
    COVER_READY,
};

/* One for each size the skins ask for */
static struct cover {
    struct dim dim;         /* 0x0: unused */
    uint32_t key;
    uint32_t track;         /* track_id() it was last asked for */
    uint8_t state;          /* enum cover_state */
} covers[SKINNABLE_SCREENS_COUNT];

static uint32_t wanted;             /* track_id() of the track to look up */
static long wanted_tick;            /* since when */
static bool posted;                 /* a lookup is in the queue */
static bool retry;                  /* look again in a second */
static bool late;                   /* and once more when playback stops */
static volatile bool holding;       /* the decoder has its memory */
static volatile bool cancel;        /* and somebody wants it */
static unsigned int decoder;        /* its thread */
#ifdef ALBUMART_CACHE_PACED
static unsigned int looker;         /* the lookup's */
static long pace_left;              /* of PACE_TIME_ALL */
#endif
#ifdef ALBUMART_CACHE_OWN_MEMORY
static int own_memory;              /* DECODE_MAX bytes, or 0 */
#endif
#ifdef HAVE_RADIO_COVERS
/* The station on the radio, "" when it has no name; not used otherwise */
static bool radio;
static char station[MAX_FMPRESET_LEN + 1];
#endif

/** Lookup requests (UI thread) **/

/* Changes with the track and with what is known of it: the tags arrive
 * after the path. An album's tracks with one embedded picture share it. */
static uint32_t track_id(const struct mp3entry *id3)
{
    uint32_t id = 0xffffffff;
    if (id3->album)
        id = crc_32(id3->album, strlen(id3->album), id);
    if (id3->has_embedded_albumart)
        id = crc_32(&id3->albumart.size, sizeof(id3->albumart.size), id);
    if (!id3->album || !id3->has_embedded_albumart ||
        global_settings.album_art == AA_PREFER_IMAGE_FILE)
        id = crc_32(id3->path, strlen(id3->path), id);
    return id;
}

static struct cover *find_cover(const struct dim *dim)
{
    for (int i = 0; i < SKINNABLE_SCREENS_COUNT; i++)
    {
        if (covers[i].dim.width == dim->width &&
            covers[i].dim.height == dim->height)
            return &covers[i];
    }
    return NULL;
}

static void request_lookup(void)
{
    if (!posted)
    {
        posted = true;
        tagcache_post_albumart();
    }
}

static bool over_bluetooth(void)
{
#ifdef HAVE_BLUETOOTH
    return pcm_current_sink() == PCM_SINK_BT;
#else
    return false;
#endif
}

static bool settling(void)
{
    return over_bluetooth() &&
           TIME_BEFORE(current_tick, wanted_tick + SETTLE_TIME);
}

static void request_redraw(void)
{
    skin_request_full_update(CUSTOM_STATUSBAR);
    skin_request_full_update(WPS);
#ifdef HAVE_RADIO_COVERS
    skin_request_full_update(FM_SCREEN);
#endif
}

/* Something plays that can have a cover, or the radio is on */
static bool playing(void)
{
#ifdef HAVE_RADIO_COVERS
    if (radio)
        return true;
#endif
    return audio_status() & AUDIO_STATUS_PLAY;
}

#ifdef HAVE_RADIO_COVERS
static void check_radio(void)
{
    char name[MAX_FMPRESET_LEN + 1];
    const char *preset = NULL;

    radio = in_radio_screen() || get_radio_status() != FMRADIO_OFF;
    if (radio && radio_get_mode() != RADIO_SCAN_MODE &&
        radio_current_preset() >= 0)
        preset = radio_get_preset_name(radio_current_preset(), name,
                                       sizeof(name));
    strmemccpy(station, preset ? preset : "", sizeof(station));
}
#endif

bool albumart_cache_found(const struct dim *dim)
{
    const struct mp3entry *id3 = get_wps_state()->id3;

    if (global_settings.album_art == AA_OFF ||
        dim->width <= 0 || dim->height <= 0 ||
        dim->width > LCD_WIDTH || dim->height > LCD_HEIGHT)
        return false;

    uint32_t id;
#ifdef HAVE_RADIO_COVERS
    check_radio();
    if (radio)
    {
        if (!station[0])
            return false;
        id = crc_32(station, strlen(station), 0);
    }
    else
#endif
    {
        if (!id3 || !id3->path[0] || !playing())
            return false;
        id = track_id(id3);
    }

    struct cover *c = find_cover(dim);
    if (!c)
    {
        /* a new skin: its sizes push out the old one's */
        static int next;
        c = &covers[next];
        next = (next + 1) % SKINNABLE_SCREENS_COUNT;
        c->dim = *dim;
        c->state = COVER_NONE;
        wanted = 0;
    }
    if (id != wanted || id != c->track)
    {
        wanted = c->track = id;
        wanted_tick = current_tick;
        /* not the last track's cover until then */
        if (settling() && (c->state != COVER_NONE ||
                           (id3 && id3->has_embedded_albumart)))
            c->state = COVER_DECODING;
        request_lookup();
    }
#ifdef HAVE_LCD_PALETTE
    /* a skin keeps its layout without a cover until there is one */
    return c->state == COVER_READY;
#else
    return c->state != COVER_NONE;
#endif
}

void set_albumart_mode(int setting)
{
    (void)setting;
    wanted = 0;
    request_redraw();
}

/** Drawing (UI thread) **/

static void cover_path(char *buf, uint32_t key)
{
    snprintf(buf, COVER_PATH_MAX, COVERS_DIR "/%08lx", (unsigned long)key);
}

/* Open a cached cover; false if there is none */
static bool open_cover(const struct dim *dim, uint32_t key,
                       struct albumart_cover *cover)
{
    char path[COVER_PATH_MAX];
    struct file_header header;

    cover_path(path, key);
    cover->fd = open(path, O_RDONLY);
    if (cover->fd < 0)
        return false;

    if (read(cover->fd, &header, sizeof(header)) != (ssize_t)sizeof(header) ||
        header.magic != FILE_MAGIC ||
        header.width == 0 || header.width > dim->width ||
        header.height > dim->height)
    {
        close(cover->fd);
        return false;
    }
    cover->width = header.width;
    cover->height = header.height;
    cover->bottom_up = header.bottom_up;
    return true;
}

#ifdef HAVE_LCD_PHOTO
/* The cover last drawn, for its rows in full colour */
static struct {
    struct dim dim;
    uint32_t key;
    int x, y;
} photo;
#endif

bool albumart_cache_open(const struct dim *dim, struct albumart_cover *cover)
{
    struct cover *c = find_cover(dim);

    if (!c || c->state != COVER_READY)
        return false;
    if (open_cover(dim, c->key, cover))
    {
#ifdef HAVE_LCD_PHOTO
        photo.dim = *dim;
        photo.key = c->key;
#endif
        return true;
    }
    /* the cache was deleted: make the cover again */
    c->state = COVER_NONE;
    request_lookup();
    return false;
}

#ifdef HAVE_LCD_PHOTO
void albumart_cache_send_photo(void)
{
    fb_data rows[2 * LCD_WIDTH] __attribute__((aligned(4)));
    struct albumart_cover cover;
    int row = lcd_photo_next(0);

    if (row < 0 || !open_cover(&photo.dim, photo.key, &cover))
        return;
    const int len = cover.width * sizeof(fb_data);
    const int most = cover.bottom_up ? 1 :
                     MIN((int)sizeof(rows) / len, LCD_PHOTO_BAND);
    for (; row >= 0; row = lcd_photo_next(row))
    {
        const int end = MIN(row + LCD_PHOTO_BAND, cover.height);
        for (int n; row < end; row += n)
        {
            n = MIN(most, end - row);
            lseek(cover.fd, sizeof(struct file_header) + len *
                  (cover.bottom_up ? cover.height - 1 - row : row), SEEK_SET);
            if (read(cover.fd, rows, n * len) != n * len)
                goto out;
            lcd_photo_rows(photo.x, row, cover.width, n, rows);
        }
    }
out:
    close(cover.fd);
}

#ifdef HAVE_DEVLOG
void albumart_cache_photo_row(int y, fb_data *row)
{
    struct albumart_cover cover;
    const int at = y - photo.y;

    if (at < 0 || at >= MIN(photo.dim.height, 32 * LCD_PHOTO_BAND) ||
        !(lcd_photo_shown() & 1u << at / LCD_PHOTO_BAND) ||
        !open_cover(&photo.dim, photo.key, &cover))
        return;
    const int len = cover.width * sizeof(fb_data);
    if (at < cover.height && photo.x >= 0 && photo.x + cover.width <= LCD_WIDTH)
    {
        lseek(cover.fd, sizeof(struct file_header) + len *
              (cover.bottom_up ? cover.height - 1 - at : at), SEEK_SET);
        read(cover.fd, row + photo.x, len);
    }
    close(cover.fd);
}
#endif
#endif

void albumart_cache_draw(struct screen *display, struct albumart_cover *cover,
                         int x, int y)
{
#ifdef HAVE_LCD_PALETTE
    const bool dither = lcd_set_dither(true);
#endif
    fb_data rows[2 * LCD_WIDTH];
    const int len = cover->width * sizeof(fb_data);
    const int most = cover->bottom_up ? 1 : (int)sizeof(rows) / len;

    for (int i = 0, n; i < cover->height; i += n)
    {
        n = MIN(most, cover->height - i);
        if (read(cover->fd, rows, n * len) != n * len)
            break;
        display->bitmap(rows, x, y + (cover->bottom_up ?
                                      cover->height - 1 - i : i),
                        cover->width, n);
    }
    close(cover->fd);
#ifdef HAVE_LCD_PALETTE
    lcd_set_dither(dither);
#endif
#ifdef HAVE_LCD_PHOTO
    photo.x = x + lcd_current_viewport->x;
    photo.y = y + lcd_current_viewport->y;
    lcd_photo_place(photo.x, photo.y, cover->width, cover->height);
#endif
}

/** Decoding (database thread) **/

#ifdef ALBUMART_CACHE_PACED
/* The sound buffer's eighths that a step of the search or the decoder wants
 * filled, and those that the redraw does, which takes up to half of it */
#define PACE_STEP       5
#define PACE_REDRAW     6

/* Bluetooth streams, and the sound buffer holds less than that */
static bool sound_low(int eighths)
{
    return over_bluetooth() &&
           (audio_status() & (AUDIO_STATUS_PLAY | AUDIO_STATUS_PAUSE)) ==
                AUDIO_STATUS_PLAY &&
           pcmbuf_free() > pcmbuf_get_bufsize() / 8 * (8 - eighths);
}

/* A new track, USB and a shutdown are events for this thread */
static void pace(int eighths)
{
    const long start = current_tick;
    const long most = MIN(PACE_TIME, pace_left);

    while (sound_low(eighths) && !cancel && !tagcache_event_waiting() &&
           TIME_BEFORE(current_tick, start + most))
        sleep(HZ / 50);
    pace_left -= current_tick - start;
}

bool albumart_cache_paced(void)
{
    return thread_self() == looker && over_bluetooth();
}

static bool paced_step(int eighths)
{
    if (!albumart_cache_paced())
        return true;
    pace(eighths);
    if (!tagcache_event_waiting())
        return true;
    retry = true;
    return false;
}

bool albumart_cache_step(void)
{
    return paced_step(PACE_STEP);
}
#endif

bool albumart_cache_cancelled(void)
{
    /* other threads load pictures with the same decoders */
    if (!holding || thread_self() != decoder)
        return false;
#ifdef ALBUMART_CACHE_PACED
    if (decoder == looker)
        pace(PACE_STEP);
#endif
    /* a plugin's decode is not on the database thread, whose events can wait */
    return cancel || (get_current_activity() != ACTIVITY_PLUGIN &&
                      tagcache_event_waiting());
}

bool albumart_cache_stop(void)
{
    const bool held = holding;
    while (holding)
    {
        cancel = true;
        sleep(1);
    }
    return held;
}

#ifdef ALBUMART_CACHE_OWN_MEMORY
void albumart_cache_reserve(bool reserve)
{
    if (!reserve)
    {
        albumart_cache_stop();
        own_memory = core_free(own_memory);
    }
    else if (own_memory <= 0 && global_settings.album_art != AA_OFF)
        own_memory = core_alloc(DECODE_MAX);
}
#endif

bool albumart_cache_release(void)
{
#ifdef ALBUMART_CACHE_OWN_MEMORY
    if (own_memory > 0)
        return false;       /* a decode is in there, not in the heap */
#endif
    return albumart_cache_stop();
}

static struct {
    int fd;
    bool started, failed;
} out;

/* Convert one row with NATIVE, which writes at its place in a whole
 * bitmap: the first row's place is all there is */
static void output_row(uint32_t row, void *in, struct scaler_context *ctx,
                       void (*native)(uint32_t, void *, struct scaler_context *))
{
    const size_t len = ctx->bm->width * sizeof(fb_data);
    struct bitmap whole = *ctx->bm;
    struct scaler_context c = *ctx;

    if (!out.started)
    {
        struct file_header header = {
            FILE_MAGIC, whole.width, whole.height, row != 0
        };
        out.started = true;
        if (write(out.fd, &header, sizeof(header)) != (ssize_t)sizeof(header))
            out.failed = true;
    }
    whole.data -= row * len;
    c.bm = &whole;
    native(row, in, &c);
    if (!out.failed && write(out.fd, ctx->bm->data, len) != (ssize_t)len)
        out.failed = true;
}

static void output_row_8(uint32_t row, void *in, struct scaler_context *ctx)
{
    output_row(row, in, ctx, format_native.output_row_8);
}

static void output_row_32(uint32_t row, void *in, struct scaler_context *ctx)
{
    output_row(row, in, ctx, format_native.output_row_32[0]);
}

static void output_row_32_yuv(uint32_t row, void *in,
                              struct scaler_context *ctx)
{
    output_row(row, in, ctx, SCALER_COPY(*format_native.output_row_32[1], ctx));
}

static unsigned int one_row_size(struct bitmap *bm)
{
    return bm->width * sizeof(fb_data);
}

static const struct custom_format format_card_rows = {
    .output_row_8 = output_row_8,
    .output_row_32 = { output_row_32, output_row_32_yuv },
    .get_size = one_row_size,
};

static bool is_bmp(const struct source *src)
{
    const char *ext = strrchr(src->path, '.');
    return !src->type && ext && !strcasecmp(ext, ".bmp");
}

/* Run the decoder; FLAGS is FORMAT_RETURN_SIZE to only ask what it takes */
static int run_decoder(int fd, const struct source *src, void *mem,
                       size_t size, int flags)
{
    struct bitmap bm = {
        .width = src->dim.width,
        .height = src->dim.height,
        .data = mem,
    };
    const int format = FORMAT_NATIVE | FORMAT_DITHER | FORMAT_RESIZE |
                       FORMAT_KEEP_ASPECT | flags;

    lseek(fd, src->pos, SEEK_SET);
    if (is_bmp(src))
    {
        int rc = read_bmp_fd(fd, &bm, size, format, &format_card_rows);
        /* the size it gives is short of the scaler's three rows */
        if (rc > 0 && (flags & FORMAT_RETURN_SIZE))
            rc += bm.width * (3 * sizeof(struct uint32_argb));
        return rc;
    }
    return clip_jpeg_fd(fd, src->type, src->size, &bm, size, format,
                        &format_card_rows);
}

/* Decode SRC, open as FD, into TEMP_FILE, with SIZE bytes at MEM */
static bool decode_to_card(int fd, const struct source *src, void *mem,
                           size_t size)
{
    long start = current_tick;

    mkdir(COVERS_DIR);
    out.started = out.failed = false;
    out.fd = creat(TEMP_FILE, 0666);
    if (out.fd < 0)
    {
        dev_log("cover: no file to write (%d)", errno);
        return false;
    }

    /* after a read error the decoders go on with zeros: errno tells */
    errno = 0;
    cpu_boost(true);
    bool ok = run_decoder(fd, src, mem, size, 0) > 0 && out.started &&
              errno != EIO && errno != ENXIO && errno != EBADF;
    cpu_boost(false);
    if (close(out.fd) < 0 || out.failed)
        ok = false;
    dev_log("cover: %s %d: %lu B, %ld ms", src->type ? "embedded" : "file",
            !ok, (unsigned long)size, (current_tick - start) * (1000 / HZ));
    (void)start;
    return ok;
}

/* Put SRC, open as FD, in the cache as COVER's */
static enum albumart_result make_cover(int fd, const struct source *src,
                                       struct cover *cover)
{
    char path[COVER_PATH_MAX];
    sector_t card_free = 0;

    volume_size(IF_MV(0,) NULL, &card_free);
    if (card_free < MIN_CARD_FREE)
        return ALBUMART_CARD_FULL;
#ifdef ALBUMART_CACHE_OWN_MEMORY
    const bool own = own_memory > 0;
    size_t size = own ? DECODE_MAX + HEAP_MARGIN : core_allocatable();
#else
    const bool own = false;
    size_t size = core_allocatable();
#endif
    if (size <= HEAP_MARGIN)
        return ALBUMART_NO_MEMORY;
    size = MIN(size - HEAP_MARGIN, DECODE_MAX);

#ifdef ALBUMART_CACHE_OWN_MEMORY
    int handle = own ? own_memory : core_alloc(size);
#else
    int handle = core_alloc(size);
#endif
    if (handle <= 0)
        return ALBUMART_NO_MEMORY;
    void *mem = core_get_data_pinned(handle);
    decoder = thread_self();
    holding = true;

    enum albumart_result result = ALBUMART_FAILED;
    int need = run_decoder(fd, src, mem, size, FORMAT_RETURN_SIZE);
    if (need > 0 && need + 2 * sizeof(long) > size)
    {
        if (need + 2 * sizeof(long) <= DECODE_MAX)
            result = ALBUMART_NO_MEMORY;
    }
    else if (need > 0)
    {
        if (cover->state != COVER_DECODING)
        {
            cover->state = COVER_DECODING;
#ifdef ALBUMART_CACHE_PACED
            /* streaming, one redraw is enough: the one with the cover */
            if (!over_bluetooth())
#endif
                request_redraw();
        }
        /* with room for its code the decoder is several times faster */
        size = MIN(size, need + 2 * sizeof(long) + jpeg_row_code_size());
        if (!own)
            core_shrink(handle, mem, size);
        if (decode_to_card(fd, src, mem, size))
            result = ALBUMART_MADE;
    }
    if (result == ALBUMART_FAILED && albumart_cache_cancelled())
        result = ALBUMART_STOPPED;
    core_put_data_pinned(mem);
    if (!own)
        core_free(handle);
    cancel = false;
    holding = false;

    cover_path(path, src->key);
    if (result == ALBUMART_MADE && rename(TEMP_FILE, path) >= 0)
        return ALBUMART_MADE;
    remove(TEMP_FILE);
    return result == ALBUMART_MADE ? ALBUMART_FAILED : result;
}

/** Lookup (database thread) **/

#ifdef HAVE_RADIO_COVERS
static int find_station(struct source *src)
{
    static const char * const types[] = {"bmp", "jpg"};
    int fd = -1;

    for (int i = 0; i < 2 && fd < 0; i++)
    {
        snprintf(src->path, sizeof(src->path), FMPRESET_PATH "/%s.%s",
                 station, types[i]);
        fd = open(src->path, O_RDONLY);
    }
    return fd;
}
#endif

/* Open the picture of TRACK, or if that is NULL of the one that plays, or
 * played last, in its file or its folder; < 0 if there is none. Not inlined:
 * the track's metadata leaves the stack before a decode. */
static int __attribute__((noinline)) find_source(struct source *src,
                                                 bool embedded,
                                                 const char *track)
{
    struct mp3entry id3;
    const char *name = src->path;
    int fd;

#ifdef HAVE_RADIO_COVERS
    if (radio && !track)
    {
        fd = embedded ? -1 : find_station(src);
        src->type = src->pos = 0;
        src->size = fd < 0 ? 0 : ffilesize(fd);
        goto found;
    }
#endif

    if (track)
    {
        if (!get_metadata(&id3, -1, track))
            return -1;
    }
    else if (audio_status())
        copy_mp3entry(&id3, audio_current_track());
    else if (!playlist_peek(0, src->path, sizeof(src->path)) ||
             !get_metadata(&id3, -1, src->path))
        return -1;

    if (embedded)
    {
        if (!id3.has_embedded_albumart ||
            (id3.albumart.type & AA_CLEAR_FLAGS_MASK) != AA_TYPE_JPG)
            return -1;
        src->type = id3.albumart.type;
        src->pos = id3.albumart.pos;
        src->size = id3.albumart.size;
        strmemccpy(src->path, id3.path, sizeof(src->path));
        /* an album's tracks share a cover */
        if (id3.album)
            name = id3.album;
        fd = open(src->path, O_RDONLY);
    }
    else
    {
        if (!find_albumart(&id3, src->path, sizeof(src->path), &src->dim))
            return -1;
        src->type = src->pos = 0;
        fd = open(src->path, O_RDONLY);
        src->size = fd < 0 ? 0 : ffilesize(fd);
    }
#ifdef HAVE_RADIO_COVERS
found:
#endif
    src->key = crc_32(&src->dim, sizeof(src->dim), 0xffffffff);
    src->key = crc_32(&src->size, sizeof(src->size), src->key);
    src->key = crc_32(name, strlen(name), src->key);
    return fd;
}

static void lookup_cover(struct cover *c)
{
    const bool file_first = global_settings.album_art == AA_PREFER_IMAGE_FILE;
    const uint32_t id = wanted;
    struct albumart_cover cached;
    struct source src = { .dim = c->dim };
    bool found = false;

    for (int i = 0; i < 2 && !found; i++)
    {
        int fd = find_source(&src, (i == 0) != file_first, NULL);
#ifdef ALBUMART_CACHE_PACED
        if (fd < 0 && retry)
        {
            /* the search was stopped, like a decode below */
#ifdef HAVE_RADIO_COVERS
            late |= !radio;
#else
            late = true;
#endif
            return;
        }
#endif
        if (fd < 0)
            continue;
        found = open_cover(&src.dim, src.key, &cached);
        if (found)
            close(cached.fd);
        /* a plugin counts on the heap it found free */
        else if (get_current_activity() != ACTIVITY_PLUGIN)
        {
            enum albumart_result result = make_cover(fd, &src, c);
            found = result == ALBUMART_MADE;
            retry |= result == ALBUMART_STOPPED;
        }
        close(fd);
        /* a cover that takes longer than its song is made after the stop */
#ifdef HAVE_RADIO_COVERS
        late |= !found && !radio;
#else
        late |= !found;
#endif
        /* skipped on: its own lookup is queued */
        if (retry || wanted != id)
            return;
    }

#ifdef ALBUMART_CACHE_PACED
    if (!paced_step(PACE_REDRAW))
        return;
#endif
    const uint8_t state = found ? COVER_READY : COVER_NONE;
    if (state != c->state || (found && src.key != c->key))
    {
        c->key = src.key;
        c->state = state;
        request_redraw();
    }
}

void albumart_cache_lookup(void)
{
    const uint32_t id = wanted;

    posted = false;
    retry = settling();
#ifdef ALBUMART_CACHE_PACED
    looker = thread_self();
    pace_left = PACE_TIME_ALL;
#endif
    for (int i = 0; i < SKINNABLE_SCREENS_COUNT && !retry && wanted == id; i++)
    {
        if (!playing())
            wanted = 0;     /* the same track played again asks again */
        /* not for a skin that is no longer in use */
        else if (covers[i].dim.width > 0 && covers[i].track == id)
            lookup_cover(&covers[i]);
    }
}

void albumart_cache_idle(void)
{
    if (retry)
        albumart_cache_lookup();
    /* the heap was short beside playback (large codecs over Bluetooth), or
     * the song */
    if (late && !audio_status() && get_current_activity() != ACTIVITY_PLUGIN)
    {
        for (int i = 0; i < SKINNABLE_SCREENS_COUNT; i++)
        {
            if (covers[i].dim.width > 0)
                lookup_cover(&covers[i]);
        }
        wanted = 0;
        late = retry;
    }
}

/** For a plugin (its thread) **/

static enum albumart_result make_size(const struct dim *dim, const char *track)
{
    const bool file_first = global_settings.album_art == AA_PREFER_IMAGE_FILE;
    enum albumart_result result = ALBUMART_NONE;
    struct cover cover = { .state = COVER_DECODING };   /* nothing to redraw */
    struct albumart_cover cached;
    struct source src = { .dim = *dim };

    for (int i = 0; i < 2 &&
         (result == ALBUMART_NONE || result == ALBUMART_FAILED); i++)
    {
        int fd = find_source(&src, (i == 0) != file_first, track);
        if (fd < 0)
            continue;
        if (open_cover(&src.dim, src.key, &cached))
        {
            close(cached.fd);
            result = ALBUMART_FOUND;
        }
        else
            result = make_cover(fd, &src, &cover);
        close(fd);
    }
    return result;
}

enum albumart_result albumart_cache_make(const char *track)
{
    enum albumart_result result = ALBUMART_FOUND;
    struct dim dim;

    if (global_settings.album_art == AA_OFF)
        return result;
    albumart_cache_stop();      /* one that began before the plugin */
    for (int i = 0; i < SKINNABLE_SCREENS_COUNT; i++)
    {
        if (!skin_get_albumart_size(i, SCREEN_MAIN, &dim))
            continue;
        result = make_size(&dim, track);
        if (result >= ALBUMART_NONE)
            break;
    }
    return result;
}

int albumart_cache_missing(int albums, int added)
{
    struct dim dim;
    sector_t card_free = 0;
    int skin = 0, side;
    DIR *dir;

    while (skin < SKINNABLE_SCREENS_COUNT &&
           !skin_get_albumart_size(skin, SCREEN_MAIN, &dim))
        skin++;
    volume_size(IF_MV(0,) NULL, &card_free);
    if (skin == SKINNABLE_SCREENS_COUNT || card_free < MIN_CARD_FREE ||
        global_settings.album_art == AA_OFF)
        return 0;
    /* a square picture's file: most are */
    side = MIN(dim.width, dim.height);
    dir = opendir(COVERS_DIR);
    if (!dir)
        return albums;
    for (struct dirent *entry; albums > 0 && (entry = readdir(dir)) != NULL;)
        albums -= dir_get_info(dir, entry).size ==
                  (off_t)(sizeof(struct file_header) +
                                side * side * sizeof(fb_data));
    closedir(dir);
    return MAX(albums, added);
}
