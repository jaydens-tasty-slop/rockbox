/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ab_glue.c's place in a game built for a PC: ../../testing/ported_games.make */
#include "../../testing/ported_games.h"
#include "ab_glue.h"

void setup();
void loop();

/* In place of ab_new.cpp's pool of 4096 bytes */
void *operator new(size_t size) { return host_allocate(size, 4096); }
void *operator new[](size_t size) { return host_allocate(size, 4096); }
void operator delete(void *block) { host_release(block); }
void operator delete[](void *block) { host_release(block); }
void operator delete(void *block, size_t) { host_release(block); }
void operator delete[](void *block, size_t) { host_release(block); }

extern "C" {

uint8_t ab_eeprom[AB_EEPROM_SIZE];

/* The sounds are worked out too, as the mixer does it on a player */
static void wait_with_sound(unsigned long ms)
{
    static unsigned long sound_ms;
    static int16_t samples[256];
    host_wait(ms);
    for (; sound_ms < host_ms; sound_ms += 6)
        ab_tones_fill(samples, 256, 44100);
}

unsigned long ab_millis(void) { return host_now(); }

void ab_delay(unsigned long ms)
{
    for (; ms >= 10; ms -= 10)
        wait_with_sound(10);
    wait_with_sound(ms);
}

void ab_idle(void) { wait_with_sound(10); }

uint8_t ab_buttons(void)
{
    unsigned keys = host_keys();
    return (keys & HOST_UP ? AB_B_UP : 0) | (keys & HOST_DOWN ? AB_B_DOWN : 0) |
           (keys & HOST_LEFT ? AB_B_LEFT : 0) | (keys & HOST_RIGHT ? AB_B_RIGHT : 0) |
           (keys & HOST_A ? AB_B_A : 0) | (keys & (HOST_B | HOST_C) ? AB_B_B : 0);
}

static uint32_t random_state = 0x2545f491;

void ab_srand(unsigned long seed) { random_state = seed ? seed : 0x2545f491; }

unsigned long ab_rand(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    return random_state ^= random_state << 5;
}

void ab_present(const uint8_t *, int) { wait_with_sound(1); }
void ab_present_gray(const uint8_t *, const uint8_t *, int) { wait_with_sound(1); }
void ab_pump(void) {}
void ab_set_led(uint8_t, uint8_t, uint8_t) {}
void ab_eeprom_dirty(void) {}
void ab_eeprom_flush(void) {}

static int sound = 1;
int ab_audio_enabled(void) { return sound; }
void ab_audio_set(int on) { sound = on; }
void ab_audio_start(void) {}

void ab_fatal(const char *message)
{
    fprintf(stderr, "%s\n", message);
    host_end();
}

/* host_data is the FX data file itself */
void ab_fx_read(uint32_t offset, void *data, uint32_t size)
{
    static FILE *file = fopen(host_data, "rb");
    memset(data, 0, size);
    if (file && !fseek(file, offset, SEEK_SET) && fread(data, 1, size, file) < size)
        return;
}

static uint8_t state[8192];
static size_t state_size;

uint8_t ab_fx_load_state(uint8_t *data, size_t size)
{
    if (state_size != size)
        return 0;
    memcpy(data, state, size);
    return 1;
}

void ab_fx_save_state(const uint8_t *data, size_t size)
{
    if (size <= sizeof(state)) {
        memcpy(state, data, size);
        state_size = size;
    }
}

}

#ifndef HOST_NO_MAIN
int main(int count, char **arguments)
{
    host_start(count, arguments);
    memset(ab_eeprom, 0xff, sizeof(ab_eeprom));
    host_load(ab_eeprom, sizeof(ab_eeprom));
    ab_srand(host_random());
    setup();
    for (int calls = 0;; calls++) {
        unsigned long before = host_ms;
        loop();
        if (host_ms != before)
            calls = 0;
        else if (calls >= 8)    /* it waits for the time to pass */
            ab_idle();
    }
}
#endif
