/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A sound card for the simulator (LD_PRELOAD) that makes no sound: it writes
 * what is played to sound.raw (44.1 kHz, stereo, 16 bits) in the current
 * folder. It keeps to the clock, which SDL's own "disk" driver doesn't: with
 * that one a stream from another player piles up.
 *
 *   gcc -shared -fPIC -O2 $(sdl2-config --cflags) simsound.c -o simsound.so
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <SDL.h>

static SDL_AudioSpec spec;
static volatile int opened, paused = 1;
static pthread_t card;

static void add_ns(struct timespec *time, long ns)
{
    time->tv_nsec += ns;
    time->tv_sec += time->tv_nsec / 1000000000;
    time->tv_nsec %= 1000000000;
}

static void *play(void *unused)
{
    FILE *file = fopen("sound.raw", "wb");
    Uint8 *block = malloc(spec.size);
    struct timespec due;

    clock_gettime(CLOCK_MONOTONIC, &due);
    while (opened && file)
    {
        memset(block, 0, spec.size);
        if (!paused)
            spec.callback(spec.userdata, block, spec.size);
        fwrite(block, spec.size, 1, file);
        add_ns(&due, spec.samples * 1000000000L / spec.freq);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &due, NULL);
    }
    if (file)
        fclose(file);
    free(block);
    return unused;
}

SDL_AudioDeviceID SDL_OpenAudioDevice(const char *name, int capture,
                                      const SDL_AudioSpec *wanted,
                                      SDL_AudioSpec *obtained, int changes)
{
    (void)name;
    (void)capture;
    (void)changes;
    spec = *wanted;
    spec.size = spec.samples * spec.channels * 2;
    *obtained = spec;
    opened = 1;
    return pthread_create(&card, NULL, play, NULL) == 0 ? 2 : 0;
}

void SDL_PauseAudioDevice(SDL_AudioDeviceID device, int pause)
{
    (void)device;
    paused = pause;
}

void SDL_CloseAudioDevice(SDL_AudioDeviceID device)
{
    (void)device;
    opened = 0;
    pthread_join(card, NULL);
}
