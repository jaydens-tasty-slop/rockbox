/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "maker.h"
#include "picture_convert.h"
#include "picture_file.h"
#include "lib/ui/ui.h"

/* The deepest: reading a song's tags, and a BMP's palette */
#ifdef SIMULATOR
#define STACK_BYTES  (64 * 1024)        /* the PC's own functions run on it */
#elif defined(HAVE_ALBUMART_CACHE)
#define STACK_BYTES  (5 * 1024)         /* and Rockbox's own decode to the card */
#else
#define STACK_BYTES  (4 * 1024)
#endif
#define REST_TICKS   (HZ / 10)  /* with nothing to do */
#define CHECKED_KEPT 64

static long stack[STACK_BYTES / sizeof(long)];
static unsigned thread;
static bool runs;
static volatile bool stopping, paused;
static volatile enum maker_state state;

static void *work;
static size_t work_size;

static int milliseconds_since(long tick)
{
    return (*rb->current_tick - tick) * (1000 / HZ);
}

static volatile unsigned changes;
static volatile int last_changed = -1;
static volatile int seen;               /* the albums before it are done */
#ifdef HAVE_ALBUMART_CACHE
static bool card_is_full;               /* for Now Playing's covers */
#else
#define card_is_full false
#endif

/* ---- pausing and stopping ---- */

static bool keep_going(void)
{
    while (paused && !stopping)
        rb->sleep(1);
    rb->yield();
    return !stopping;
}

void maker_pause(bool pause)
{
    paused = pause;
}

/* ---- one album ---- */

static void changed(int number)
{
    last_changed = number;
    changes++;
}

static void make_picture(const struct album *album,
                         const struct picture_source *source)
{
    enum convert_result result = CONVERT_BAD_PICTURE;

    if (source->kind != PICTURE_NONE) {
        if (!picture_file_begin())
            return;
        result = picture_convert(source, work, work_size, keep_going);
    }
    if (result == CONVERT_DONE)
        picture_file_finish(album->key, source->stamp);
    else if (result == CONVERT_BAD_PICTURE)
        picture_file_mark_missing(album->key, source->stamp);
}

/* `check`: also when it has one, in case its picture was changed */
static void look_at_album(int number, bool check)
{
    static struct album album;
    static struct picture_source source;
    uint32_t stamp = 0;

    if (!album_read(number, &album))
        return;
    enum picture_state before = picture_file_state(album.key, &stamp);
    if (before != PICTURE_UNKNOWN && !check)
        return;
    long start = *rb->current_tick;
    ui_boost_cpu(true);
    if (picture_source_find(&album, &source, work) &&
        (before == PICTURE_UNKNOWN || stamp != source.stamp)) {
        make_picture(&album, &source);
        changed(number);
        ui_log("picture %d: %d ms", number, milliseconds_since(start));
    }
    ui_boost_cpu(false);
}

/* ---- Now Playing's covers ---- */

#ifdef HAVE_ALBUMART_CACHE

static volatile bool making_all, lacks_memory; /* Now Playing's covers too */
static volatile bool in_core;           /* Rockbox decodes on our thread */
static volatile int next_of_all;

static enum albumart_result make_cover_of(const char *song)
{
    enum albumart_result result;

    if (!song)
        return ALBUMART_NONE;
    in_core = true;
    result = stopping ? ALBUMART_STOPPED : rb->albumart_cache_make(song);
    in_core = false;
    return result;
}

static enum albumart_result make_theme_cover(int number)
{
    static struct album album;
    enum albumart_result result;
    long start = *rb->current_tick;

    if (!album_read(number, &album))
        return ALBUMART_NONE;
    ui_boost_cpu(true);
    result = make_cover_of(picture_source_song(&album, false));
    if (result == ALBUMART_NONE || result == ALBUMART_FAILED)
        result = make_cover_of(picture_source_song(&album, true));
    ui_boost_cpu(false);
    if (result != ALBUMART_FOUND)
        ui_log("cover %d: %d, %d ms", number, result, milliseconds_since(start));
    return result;
}

static void make_next_of_all(void)
{
    look_at_album(next_of_all, false);
    switch (make_theme_cover(next_of_all)) {
    case ALBUMART_STOPPED:              /* playback needs its memory first */
        rb->sleep(HZ / 2);
        break;
    case ALBUMART_NO_MEMORY:
        lacks_memory = true;
        making_all = false;
        break;
    case ALBUMART_CARD_FULL:
        card_is_full = true;
        break;
    default:
        next_of_all++;
    }
}

static bool more_of_all(void)
{
    if (making_all && next_of_all >= album_count()) {
        making_all = false;
        seen = album_count();
        ui_log("all covers looked at");
    }
    return making_all;
}

static void leave_core(void)
{
    while (in_core) {
        rb->albumart_cache_stop();
        rb->sleep(1);
    }
}

void maker_make_all(void)
{
    if (!runs || making_all || state == MAKER_CARD_FULL)
        return;
    lacks_memory = false;
    next_of_all = 0;
    state = MAKER_AT_WORK;
    making_all = true;
}

bool maker_lacks_memory(void)
{
    return lacks_memory;
}

#else

void maker_make_all(void) {}
bool maker_lacks_memory(void) { return false; }

#endif

/* ---- which one ---- */

static struct mutex wishes_in_use;
static int wishes[MAX_WISHES], wish_count;

/* Those looked at lately, not to look again */
static int checked[CHECKED_KEPT];
static int next_checked;

static bool was_checked(int number)
{
    for (int i = 0; i < CHECKED_KEPT; i++)
        if (checked[i] == number)
            return true;
    return false;
}

static void remember_checked(int number)
{
    checked[next_checked] = number;
    next_checked = (next_checked + 1) % CHECKED_KEPT;
}

void maker_wish(const int *numbers, int count)
{
    if (!runs)
        return;
    rb->mutex_lock(&wishes_in_use);
    wish_count = MIN(count, MAX_WISHES);
    rb->memcpy(wishes, numbers, wish_count * sizeof(wishes[0]));
    rb->mutex_unlock(&wishes_in_use);
}

/* The first wish not fulfilled yet, or -1 */
static int next_wish(void)
{
    int number = -1;

    rb->mutex_lock(&wishes_in_use);
    for (int i = 0; i < wish_count && number < 0; i++)
        if (!was_checked(wishes[i]))
            number = wishes[i];
    rb->mutex_unlock(&wishes_in_use);
    return number;
}

static void make_pictures(void)
{
    while (keep_going() && !picture_file_is_full() && !card_is_full) {
        int wish = next_wish();

        if (wish >= 0) {
            look_at_album(wish, true);
            remember_checked(wish);
#ifdef HAVE_ALBUMART_CACHE
        } else if (more_of_all()) {
            make_next_of_all();
#endif
        } else if (seen < album_count()) {
            look_at_album(seen, false);
            seen++;
        } else {
            state = MAKER_DONE;
            rb->sleep(REST_TICKS);
        }
    }
    if (!stopping)
        state = MAKER_CARD_FULL;
}

/* ---- the thread ---- */

static bool prepare_list(void)
{
    if (!album_list_is_current() &&
        !album_list_build(work, work_size, keep_going))
        return false;
    return album_list_open();
}

static void maker_thread(void)
{
    long start = *rb->current_tick;

    rb->yield();        /* a simulator's thread can't end before its first */
    ui_boost_cpu(true);
    bool listed = prepare_list();
    ui_boost_cpu(false);
    if (listed) {
        picture_file_open(album_count());
        ui_log("%d albums: %d ms", album_count(), milliseconds_since(start));
        state = MAKER_AT_WORK;
        make_pictures();
    } else
        state = MAKER_LIST_FAILED;
}

bool maker_start(void *the_work, size_t the_size)
{
    work = the_work;
    work_size = the_size;
    state = MAKER_LISTING;
    stopping = paused = false;
    wish_count = seen = 0;
#ifdef HAVE_ALBUMART_CACHE
    making_all = lacks_memory = card_is_full = false;
#endif
    rb->memset(checked, -1, sizeof(checked));
    rb->mutex_init(&wishes_in_use);
    thread = rb->create_thread(maker_thread, stack, sizeof(stack), 0, "covers"
                               IF_PRIO(, PRIORITY_BACKGROUND) IF_COP(, CPU));
    runs = thread != 0;
    return runs;
}

void maker_stop(void)
{
    long start = *rb->current_tick;

    if (!runs)
        return;
    stopping = true;
#ifdef HAVE_ALBUMART_CACHE
    leave_core();
#endif
    rb->thread_wait(thread);
    runs = false;
    ui_log("maker stopped: %d ms", milliseconds_since(start));
    picture_file_close();
    album_list_close();
}

enum maker_state maker_state(void)
{
    return state;
}

unsigned maker_changes(void)
{
    return changes;
}

int maker_last(void)
{
    return last_changed;
}

int maker_albums_seen(void)
{
#ifdef HAVE_ALBUMART_CACHE
    if (making_all)
        return next_of_all;
#endif
    return seen;
}
