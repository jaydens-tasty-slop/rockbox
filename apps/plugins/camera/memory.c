/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "memory.h"
#include "arena.h"
#include "device.h"
#include "lib/ui/ui.h"

#define ALIGNMENT 32

static uint8_t card_buffer[CARD_BUFFER_SIZE] __attribute__((aligned(ALIGNMENT)));
static struct avi_index video_index;

const struct avi_memory video_memory = {
    card_buffer, sizeof(card_buffer), &video_index
};

static uint8_t *audio_memory;
static size_t audio_memory_size;

bool memory_take(void)
{
    size_t size, starter_size;
    uint8_t *memory = arena_work_memory(&size);
    const void *starter_end = rb->plugin_get_buffer(&starter_size);

    ALIGN_BUFFER(memory, size, ALIGNMENT);
    starter_size = ALIGN_UP(arena_used(starter_end), ALIGNMENT);
    if (size < starter_size + camera_memory())
        return false;
    audio_memory = memory + starter_size;
    audio_memory_size = size - starter_size;
    ui_log("audio memory %d KB", (int)(audio_memory_size / 1024));
    arena_save(starter_end, memory);
    return true;
}

void memory_give_back(void)
{
    camera_close();
    arena_restore();
}

void *memory_after(size_t used, size_t *size)
{
    used = ALIGN_UP(used, ALIGNMENT);
    *size = audio_memory_size > used ? audio_memory_size - used : 0;
    return audio_memory + used;
}
