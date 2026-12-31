/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "memory.h"
#include "lib/ui/ui_texts.h"
#include "src/puzzles.h"
#include <setjmp.h>

extern bool audiobuf_available; /* rbmalloc.c: the music's, not taken yet */

char *giant_buffer;             /* where the heap starts, for rbmalloc.c */

static struct area { char *start; size_t size; } areas[2];
static int area_count;

bool music_refused;

static jmp_buf *way_out;        /* of what with_memory() is doing */

/* Kept for the menus in one piece: after long play the heap is all small
 * gaps, however much of it is free */
#define MENUS_MEMORY 4096
static void *menus_memory;

/* What the allocator itself needs at the start of the first area */
#define POOL_BYTES 4096
/* Fifteen, the smallest, takes this on the YP3, the allocator's part with it,
 * and 2 KB more on the YP3-T28M */
#define SMALLEST_PUZZLE 11984

size_t heap_open(void)
{
    size_t size = 0;
#ifdef HAVE_TOUCHSCREEN
    char *memory = ui_plugin_memory(&size);     /* beside the texts */
#else
    char *memory = rb->plugin_get_buffer(&size);
#endif

    area_count = 0;
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
    /* no music beside plugins: its memory is the puzzle's from the start.
     * Beside the larger games little is left of the plugins', and beside a
     * theme with large fonts little of the music's, or none. */
    struct area plugins = { memory, size }, music;

    music.start = rb->plugin_get_audio_buffer(&music.size);
    audiobuf_available = false;
    areas[area_count++] = music.size >= plugins.size ? music : plugins;
    areas[area_count] = music.size >= plugins.size ? plugins : music;
    if (areas[area_count].size >= 1024)
        area_count++;
#else
    areas[area_count++] = (struct area){ memory, size };
#endif
    return areas[0].size;
}

long *heap_take_stack(size_t size)
{
    char *end;

#ifndef HAVE_SHARED_CODEC_PLUGIN_BUFFER
    /* beside the largest games the program leaves no room for the stack */
    if (areas[0].size < size + POOL_BYTES) {
        struct area music;

        music.start = take_audiobuf(&music.size);
        if (!music.start)
            return NULL;
        if (areas[0].size >= 1024)
            areas[area_count++] = areas[0];
        areas[0] = music;
    }
#endif
    if (areas[0].size < size + POOL_BYTES ||
        heap_size() < size + SMALLEST_PUZZLE)
        return NULL;
    end = areas[0].start + areas[0].size - size;
    end -= (uintptr_t)end & 7;
    /* init_memory_pool() rounds up what comes first, and can end its last
     * block that much too late */
    areas[0].size = end - areas[0].start - 16;
    return (long *)end;
}

void heap_clear(void)
{
    giant_buffer = areas[0].start;
    menus_memory = NULL;
    memset(giant_buffer, 0, 4);         /* the mark of one in use */
    init_memory_pool(areas[0].size, giant_buffer);
    for (int i = 1; i < area_count; i++)
        add_new_area(areas[i].start, areas[i].size, giant_buffer);
}

void heap_add(void *start, size_t size)
{
    if (area_count < (int)ARRAYLEN(areas))
        areas[area_count++] = (struct area){ start, size };
    add_new_area(start, size, giant_buffer);
}

size_t heap_size(void)
{
    size_t size = 0;

    if (audiobuf_available)
        return SIZE_MAX;
    for (int i = 0; i < area_count; i++)
        size += areas[i].size;
    return size;
}

void heap_give_to_usb(void)
{
    area_count = 0;
    giant_buffer = NULL;
    rb->plugin_release_audio_buffer();
    rb->default_event_handler(SYS_USB_CONNECTED);
}

bool with_memory(void (*work)(void))
{
    jmp_buf here, *before = way_out;

    if (setjmp(here)) {
        way_out = before;
        return false;
    }
    way_out = &here;
    work();
    way_out = before;
    return true;
}

/* ---- stopping it ---- */

static bool (*asked)(void);     /* NULL: it can't be stopped now */
static bool stopped;

enum work_end with_memory_until(void (*work)(void), bool (*stop_asked)(void))
{
    bool done;

    asked = stop_asked;
    stopped = false;
    music_refused = false;
    done = with_memory(work);
    asked = NULL;
    return done ? WORK_DONE : stopped ? WORK_STOPPED :
           music_refused ? WORK_REFUSED : WORK_OUT_OF_MEMORY;
}

void let_time_pass(void)
{
    static long looked_at;

    if (*rb->current_tick == looked_at)
        return;
    looked_at = *rb->current_tick;
    rb->yield();
    if (asked && asked()) {
        stopped = true;
        longjmp(*way_out, 1);
    }
}

/* ---- */

void leave_memory_for_menus(void)
{
    if (!menus_memory)
        menus_memory = smalloc(MENUS_MEMORY);
}

bool use_menus_memory(void)
{
    if (!menus_memory)
        return false;
    sfree(menus_memory);
    menus_memory = NULL;
    return true;
}

void out_of_memory(void)
{
    if (way_out)
        longjmp(*way_out, 1);
#ifdef PUZZLES_TOUCH
    if (music_refused)
        leave_quietly();
#endif
    fatal("Out of memory");
}
