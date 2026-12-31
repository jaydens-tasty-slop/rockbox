/* SPDX-License-Identifier: GPL-2.0-or-later */
/* pk_glue.c's place in a game built for a PC: ../../testing/ported_games.make */
#include "../../testing/ported_games.h"
#include <dirent.h>
#include <sys/stat.h>
#include <fcntl.h>
#include "pk_glue.h"

/* In place of pk_libc.cpp's 2048 bytes, which it never takes back */
void *operator new(size_t size) { return host_allocate(size, 2048); }
void *operator new[](size_t size) { return host_allocate(size, 2048); }
void operator delete(void *block) { free(block); }
void operator delete[](void *block) { free(block); }
void operator delete(void *block, size_t) { free(block); }
void operator delete[](void *block, size_t) { free(block); }

extern "C" {

long pk_ticks(void) { return host_now() / 10; }
void pk_idle(void) { host_wait(10); }

int pk_pump(void)
{
    host_wait(1);
    return 0;
}

uint8_t pk_buttons(void)
{
    unsigned keys = host_keys();
    return (keys & HOST_UP ? PK_B_UP : 0) | (keys & HOST_DOWN ? PK_B_DOWN : 0) |
           (keys & HOST_LEFT ? PK_B_LEFT : 0) | (keys & HOST_RIGHT ? PK_B_RIGHT : 0) |
           (keys & HOST_A ? PK_B_A : 0) | (keys & HOST_B ? PK_B_B : 0) |
           (keys & HOST_C ? PK_B_C : 0);
}

uint16_t pk_rgb(int r, int g, int b) { return r >> 3 << 11 | g >> 2 << 5 | b >> 3; }
void pk_viewport(int, int) {}
void pk_flush(void) {}

void pk_blit(const uint16_t *pixels, int, int w, int h)
{
    static volatile uint16_t seen;  /* what is shown has to be readable */
    for (int i = 0; i < w * h; i++)
        seen = pixels[i];
}

/* What the game wrote is in the current folder, and goes before its data */
static const char *find(const char *name)
{
    static char path[512];
    snprintf(path, sizeof(path), "files/%s", name);
    if (access(path, F_OK))
        snprintf(path, sizeof(path), "%s/%s", host_data, name);
    return path;
}

static const char *own(const char *name)
{
    static char path[512];
    snprintf(path, sizeof(path), "files/%s", name);
    for (char *slash = strchr(path, '/'); slash; slash = strchr(slash + 1, '/')) {
        *slash = 0;
        mkdir(path, 0777);
        *slash = '/';
    }
    return path;
}

int pk_file_exists(const char *name) { return !access(find(name), F_OK); }
int pk_file_open(const char *name) { return open(find(name), O_RDONLY); }
int pk_file_create(const char *name, int truncate)
{
    return open(own(name), O_RDWR | O_CREAT | (truncate ? O_TRUNC : 0), 0666);
}
int pk_file_write(int file, const void *data, size_t size) { return write(file, data, size); }
int pk_file_read(int file, void *data, size_t size) { return read(file, data, size); }
void pk_file_seek(int file, long at) { lseek(file, at, SEEK_SET); }
void pk_file_close(int file) { close(file); }

int pk_file_load(const char *name, void *data, size_t size)
{
    int file = pk_file_open(name);
    int complete = file >= 0 && read(file, data, size) == (ssize_t)size;
    if (file >= 0)
        close(file);
    return complete;
}

void pk_file_save(const char *name, const void *data, size_t size)
{
    int file = pk_file_create(name, 1);
    if (file < 0)
        return;
    if (write(file, data, size) < (ssize_t)size)
        fprintf(stderr, "%s: not saved\n", name);
    close(file);
}

static DIR *listing;

int pk_dir_open(const char *name)
{
    if (listing)
        closedir(listing);
    listing = opendir(find(name));
    return listing != NULL;
}

int pk_dir_next(char *name, size_t size)
{
    struct dirent *entry;
    while (listing && (entry = readdir(listing))) {
        if (entry->d_type != DT_DIR || entry->d_name[0] == '.')
            continue;
        snprintf(name, size, "%s", entry->d_name);
        return 1;
    }
    if (listing)
        closedir(listing);
    listing = NULL;
    return 0;
}

const uint8_t *pk_assets_load(const char *name)
{
    int file = pk_file_open(name);
    off_t size = file < 0 ? -1 : lseek(file, 0, SEEK_END);
    if (size < 0) {
        fprintf(stderr, "no %s\n", name);
        exit(2);
    }
    uint8_t *data = (uint8_t *)malloc(size);    /* of just its size */
    lseek(file, 0, SEEK_SET);
    if (read(file, data, size) < size)
        exit(2);
    close(file);
    return data;
}

/* Sounds play for two seconds, without a sound */
static struct { unsigned long end; int paused; } voices[PK_VOICES];

int pk_voice_play(int voice, const char *, int, int loop, int)
{
    if (voice < 0 || voice >= PK_VOICES)
        return 0;
    voices[voice].end = loop ? ~0ul : host_ms + 2000;
    return 1;
}
void pk_voice_stop(int voice) { voices[voice].end = 0; }
void pk_voice_loop(int voice, int loop) { voices[voice].end = loop ? ~0ul : host_ms + 2000; }
void pk_voice_pause(int voice, int paused) { voices[voice].paused = paused; }
int pk_voice_active(int voice) { return host_ms < voices[voice].end; }
void pk_audio_poll(void) {}
void pk_tone(int, int, int, int) {}
void pk_tone_stop(void) {}

}

int main(int count, char **arguments)
{
    host_start(count, arguments);
    host_ms += host_random() % 5000;    /* games take their seed from it */
    pk_main();
    host_end();
}
