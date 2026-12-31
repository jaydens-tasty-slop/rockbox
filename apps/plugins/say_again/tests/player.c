/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <math.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include "player.h"
#include "../talk.h"
#include "../groove.h"
#include "../saved.h"

#define FRAMES_A_TICK (PLAYER_RATE / HZ)

struct test_player player;
struct saved saved;

static long tick;
static struct user_settings settings;
static char *memory;

/* ---- the microphone ---- */

static struct {
    record_callback ready;
    int16_t *frame;
    size_t bytes_left;
} recording;

static void record(record_callback ready, void *status, void *start,
                   size_t size)
{
    (void)status;
    recording.ready = ready;
    recording.frame = start;
    recording.bytes_left = size;
    player.microphone_is_open = true;
}

static void stop_recording(void)
{
    player.microphone_is_open = false;
}

static void record_frame(double sample)
{
    int value = MAX(MIN(lrint(sample), INT16_MAX), INT16_MIN);

    recording.frame[0] = recording.frame[1] = value;
    recording.frame += 2;
    recording.bytes_left -= 4;
    if (recording.bytes_left > 0)
        return;
    void *start = NULL;
    recording.ready(&start, &recording.bytes_left);
    recording.frame = start;
}

/* ---- the sound output ---- */

static struct {
    const struct mixer_play_cbs *callbacks;     /* NULL: stopped */
    const int16_t *frame;
    size_t bytes_left;
} playing;

static void play(int channel, const struct mixer_play_cbs *callbacks,
                 const void *start, size_t size)
{
    (void)channel, (void)start, (void)size;
    playing.callbacks = callbacks;
    playing.bytes_left = 0;
}

static void stop_playing(int channel)
{
    (void)channel;
    playing.callbacks = NULL;
}

static int play_status(int channel)
{
    (void)channel;
    return playing.callbacks ? CHANNEL_PLAYING : CHANNEL_STOPPED;
}

static size_t bytes_waiting(int channel)
{
    (void)channel;
    return playing.bytes_left;
}

static void play_frame(void)
{
    if (playing.bytes_left == 0) {
        const void *start = NULL;
        playing.callbacks->get_more(&start, &playing.bytes_left);
        playing.frame = start;
    }
    if (playing.bytes_left == 0) {
        playing.callbacks = NULL;
        return;
    }
    if (player.played_count < (int)ARRAYLEN(player.played))
        player.played[player.played_count++] = playing.frame[0];
    playing.frame += 2;
    playing.bytes_left -= 4;
}

/* ---- time ---- */

static void pass_tick(room_sound sound)
{
    for (int i = 0; i < FRAMES_A_TICK; i++) {
        double seconds = tick / (double)HZ + i / (double)PLAYER_RATE;
        if (player.microphone_is_open)
            record_frame(sound ? sound(seconds) : 0);
        if (playing.callbacks) {
            player.heard_itself |= player.microphone_is_open;
            play_frame();
        }
    }
    tick++;
}

void live(double seconds, room_sound sound)
{
    for (int ticks = lrint(seconds * HZ); ticks > 0; ticks--) {
        pass_tick(sound);
        talk_tick(tick);
    }
}

static unsigned sleep_ticks(unsigned ticks)
{
    while (ticks--)
        pass_tick(NULL);
    return 0;
}

/* ---- memory and music ---- */

static void *get_memory(size_t *size)
{
    free(memory);
    memory = malloc(player.memory);
    *size = player.memory;
    player.memory_is_taken = true;
    return memory;
}

static void release_memory(void)
{
    player.memory_is_taken = false;
}

static struct mp3entry *current_track(void)
{
    static struct mp3entry track = { .elapsed = 61000, .offset = 976000 };

    return &track;
}

static bool music;

bool music_is_playing(void)
{
    return music && !player.memory_is_taken;
}

static void play_music(unsigned long elapsed, unsigned long offset)
{
    (void)offset;
    player.music_restarts++;
    player.music_elapsed = elapsed;
}

/* ---- noises.c's place: a tenth of a second of one ---- */

static int noise_left;

void noise_start(enum noise noise, int rate)
{
    (void)noise;
    noise_left = rate / 10;
}

int noise_read(int16_t *samples, int count)
{
    count = MIN(count, noise_left);
    for (int i = 0; i < count; i++)
        samples[i] = 1000;
    noise_left -= count;
    return count;
}

/* ---- files, in the test's own folder ---- */

static int open_file(const char *path, int flags, ...)
{
    int file = open(path, flags, 0666);

    player.open_files += file >= 0;
    return file;
}

static int close_file(int file)
{
    player.open_files--;
    return close(file);
}

static ssize_t write_file(int file, const void *data, size_t size)
{
    int count = MIN((int)size, player.file_room);

    player.file_room -= count;
    return write(file, data, count);
}

static bool folder_exists(const char *path)
{
    struct stat status;

    return stat(path, &status) == 0;
}

static int make_folder(const char *path)
{
    return mkdir(path, 0777);
}

static char *next_name(char *path, const char *folder, const char *prefix,
                       const char *suffix, int digits)
{
    for (int number = 1; number < 1000; number++) {
        snprintf(path, MAX_PATH, "%s/%s%0*d%s", folder, prefix, digits, number,
                 suffix);
        if (access(path, F_OK) != 0)
            return path;
    }
    return NULL;
}

/* ---- what is of no interest ---- */

static void ignore_source(int source) { (void)source; }
static void ignore_input(int source, unsigned flags)
{
    (void)source, (void)flags;
}
static void ignore_gain(int left, int right, int type)
{
    (void)left, (void)right, (void)type;
}
static void nothing(void) { }
static void ignore_rate(unsigned rate) { (void)rate; }
static unsigned get_rate(void) { return PLAYER_RATE; }
static void ignore_amplitude(int channel, unsigned amplitude)
{
    (void)channel, (void)amplitude;
}
static int first_of_list(unsigned long value, const unsigned long *list,
                         int count, bool is_signed)
{
    (void)value, (void)list, (void)count, (void)is_signed;
    return 0;
}
static char *find_last(const char *text, int c) 
{
    return (char *)strrchr(text, c);
}

static size_t copy_text(char *to, const char *from, size_t size)
{
    return snprintf(to, size, "%s", from);
}

static const unsigned long rates[] = { PLAYER_RATE };
static const struct test_api api = {
    &tick, &settings, rates, rand, sleep_ticks, strcmp, find_last,
    copy_text, strcasecmp,
    get_memory, release_memory, current_track, play_music,
    first_of_list, ignore_source, ignore_input, ignore_gain, nothing, nothing,
    record, stop_recording,
    get_rate, ignore_rate, ignore_amplitude, play, stop_playing, play_status,
    bytes_waiting,
    open_file, close_file, write_file, lseek, remove, make_folder,
    folder_exists, next_name,
};
const struct test_api *rb = &api;

/* ---- for the tests ---- */

void player_forget(void)
{
    player.played_count = 0;
}

void player_reset(void)
{
    talk_stop(false);
    memset(&player, 0, sizeof(player));
    player.memory = 4 << 20;
    player.file_room = INT_MAX;
    strcpy(settings.rec_directory, "Recordings");
    saved = (struct saved){ .voice = VOICE_SQUEAKY, .sensitivity = 1 };
    music = true;
}
