/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "arena.h"

#ifdef SIMULATOR
/* About what the D30 leaves beside the scanner; beside the Camera app it's
 * 60 KB less (sim/device.c can ask for them). A simulator may give more. */
#define MOST_WORK_MEMORY (250 * 1024)
#endif

static uint8_t *copy;                   /* NULL: nothing is saved */
static size_t copy_size;
static uint32_t copy_sum;

/* A simulator's plugins aren't in the arena, only what they ask for */
static uint8_t *arena_start(void)
{
#ifdef SIMULATOR
    size_t size;

    return rb->plugin_get_buffer(&size);
#else
    return (uint8_t *)SL6801_PLUGIN_BASE;
#endif
}

size_t arena_used(const void *end)
{
    return ALIGN_UP((const uint8_t *)end - arena_start(), 4);
}

void arena_save(const void *end, void *new_copy)
{
    copy = new_copy;
    copy_size = arena_used(end);
    rb->memcpy(copy, arena_start(), copy_size);
    copy_sum = rb->crc_32(copy, copy_size, 0xffffffff);
    /* Nothing may write to the arena once it is lent. The SL6806 has no
     * cache, and this waits for its last writes; a cache's changed lines
     * would have to go now. */
    rb->commit_discard_idcache();
}

void arena_restore(void)
{
    if (!copy)
        return;
    rb->memcpy(arena_start(), copy, copy_size);
    /* there is code in it that runs next */
    rb->commit_discard_idcache();
    if (rb->crc_32(arena_start(), copy_size, 0xffffffff) != copy_sum)
        rb->panicf("camera: the plugin's memory is damaged");
    rb->memset(copy, 0, copy_size);
    copy = NULL;
}

void *arena_work_memory(size_t *size)
{
    uint8_t *start = rb->plugin_get_audio_buffer(size);

#ifdef SIMULATOR
    *size = MIN(*size, MOST_WORK_MEMORY);
#else
    extern uint8_t plugin_start_addr[];

    if (!start || plugin_start_addr < start)
        *size = 0;
    else
        *size = plugin_start_addr - start;
#endif
    return start;
}
