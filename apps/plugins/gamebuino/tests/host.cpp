/* SPDX-License-Identifier: GPL-2.0-or-later */
/* gb_glue.c's place in a game built for a PC: ../../testing/ported_games.make */
#include "../../testing/ported_games.h"
#include <fcntl.h>
#include "gb_glue.h"

/* In place of the heap in gb.cpp */
void *gb_alloc(size_t size) { return host_allocate(size, GB_HEAP_MAX); }
void gb_release(void *block) { host_release(block); }

extern "C" {

static void wait_with_sound(unsigned long ms)
{
    static unsigned long sound_ms;
    static int16_t samples[256];
    host_wait(ms);
    for (; sound_ms < host_ms; sound_ms += 6) {
        gb_sound_fill(samples, 256, 44100);
        if (gb_game.synth)
            gb_game.synth(samples, 256, 44100);
    }
}

uint8_t gb_save_data[GB_SAVE_MAX];
static int save_loaded;

void gb_save_load(size_t size) { save_loaded = host_load(gb_save_data, size); }
int gb_save_loaded(void) { return save_loaded; }
void gb_save_dirty(void) {}

unsigned long gb_millis(void) { return host_now() / 10 * 10; }
void gb_idle(void) { wait_with_sound(10); }
void gb_pump(void) { wait_with_sound(1); }

static uint32_t random_state = 0x2545f491;

void gb_srand(uint32_t seed) { random_state = seed ? seed : 0x2545f491; }

uint32_t gb_rand(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    return random_state ^= random_state << 5;
}

uint8_t gb_buttons(void)
{
    unsigned keys = host_keys();
    return (keys & HOST_UP ? GB_B_UP : 0) | (keys & HOST_DOWN ? GB_B_DOWN : 0) |
           (keys & HOST_LEFT ? GB_B_LEFT : 0) | (keys & HOST_RIGHT ? GB_B_RIGHT : 0) |
           (keys & HOST_A ? GB_B_A : 0) | (keys & HOST_B ? GB_B_B : 0) |
           (keys & HOST_C ? GB_B_MENU : 0);
}

static volatile uint8_t seen;       /* what is shown has to be readable */

void gb_present(const uint8_t *pixels, const uint16_t *palette, int indexed)
{
    size_t size = gb_game.width * gb_game.height;
    size = indexed ? size / 2 : size * 2;
    for (size_t i = 0; i < size; i++)
        seen = pixels[i];
    for (int i = 0; indexed && i < 16; i++)
        seen = palette[i];
    wait_with_sound(1);
}

void gb_blit_rect(int, int, int w, int h, const uint16_t *pixels)
{
    for (int i = 0; i < w * h; i++)
        seen = pixels[i];
}

int gb_vformat(char *text, size_t size, const char *format, va_list values)
{
    return vsnprintf(text, size, format, values);
}

void gb_quit(void) { host_end(); }

void gb_fatal(const char *message)
{
    fprintf(stderr, "%s\n", message);
    host_end();
}

void *gb_big_buffer(size_t *size)
{
    static void *memory;
    *size = 1024 * 1024;
    return memory ? memory : memory = malloc(*size);
}

void *gb_heap_area(size_t *size) { return gb_big_buffer(size); }

/* host_data is the game's folder: the .dat and .wav files are kept there */
int gb_file_open(const char *name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", host_data, name);
    return open(path, O_RDONLY);
}

int gb_file_read(int file, void *data, size_t size) { return read(file, data, size); }
long gb_file_seek(int file, long offset, int from) { return lseek(file, offset, from); }
void gb_file_close(int file) { close(file); }

int gb_data_read(const char *name, uint32_t offset, void *data, size_t size)
{
    int file = gb_file_open(name);
    if (file < 0)
        return -1;
    int got = lseek(file, offset, SEEK_SET) == (off_t)offset ? read(file, data, size) : -1;
    close(file);
    return got;
}

int gb_audio_enabled(void) { return 1; }
int gb_player_playing(void) { return 0; }
void gb_open_menu(void) {}
void gb_audio_start(void) {}
void gb_audio_lock(int) {}

/* Music plays without a sound: for ten seconds, or for good */
static unsigned long music_end;
void gb_music_buffer(void *buffer, size_t size) { if (buffer) memset(buffer, 0, size); }
int gb_music_play(const char *, int loop)
{
    music_end = loop ? ~0ul : host_ms + 10000;
    return 1;
}
void gb_music_stop(void) { music_end = 0; }
int gb_music_playing(void) { return host_ms < music_end; }

}

int main(int count, char **arguments)
{
    host_start(count, arguments);
    gb_srand(host_random());
    setup();
    for (int calls = 0;; calls++) {
        unsigned long before = host_ms;
        loop();
        if (host_ms != before)
            calls = 0;
        else if (calls >= 8)    /* it waits for the time to pass */
            gb_idle();
    }
}
