/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the tests/host.* of the ported games share: time that passes only when
 * the game waits, random keys, and the save file. The program is run as
 *
 *     game SEED SECONDS SAVE_FILE [DATA_DIRECTORY]
 *
 * and ends after so many seconds of the game's time. Pokitto games keep their
 * files in ./files instead. */
#ifndef PORTED_GAMES_H
#define PORTED_GAMES_H
#include <malloc.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>

enum { HOST_UP = 1, HOST_DOWN = 2, HOST_LEFT = 4, HOST_RIGHT = 8,
       HOST_A = 16, HOST_B = 32, HOST_C = 64 };

static unsigned long host_ms = 10, host_end_ms;
static const char *host_save_name, *host_data = ".";
static void *host_save;             /* written to the save file at the end */
static size_t host_save_size;
static uint32_t host_key_state;

static void host_stopped(int number)
{
    char text[64];
    (void)number;
    if (write(2, text, snprintf(text, sizeof(text), "\nHOST END after %lu s\n", host_ms / 1000)) < 0)
        _exit(1);
    _exit(0);
}

/* A division by 0 gives 0 on the players' ARM, with the dividend left over: that
 * for x86's (i)div, and on with what comes after it */
static void host_divided(int number, siginfo_t *what, void *context)
{
    greg_t *registers = ((ucontext_t *)context)->uc_mcontext.gregs;
    const uint8_t *code = (const uint8_t *)registers[REG_EIP];
    (void)what;
    while (*code == 0x66 || *code == 0x65)
        code++;
    int bytes = *code == 0xf6, form = code[1] >> 6, base = code[1] & 7;
    if ((*code | 1) != 0xf7 || (code[1] & 0x30) != 0x30) {
        signal(number, SIG_DFL);
        return;
    }
    code += 2;
    if (form != 3 && base == 4)
        base = *code++ & 7;
    code += form == 1 ? 1 : form == 2 || (form == 0 && base == 5) ? 4 : 0;
    if (bytes)          /* al divided, ah left over */
        registers[REG_EAX] = (registers[REG_EAX] & 0xff) << 8;
    else {
        registers[REG_EDX] = registers[REG_EAX];
        registers[REG_EAX] = 0;
    }
    registers[REG_EIP] = (greg_t)code;
}

static void host_end(void);

static void host_start(int count, char **arguments)
{
    if (count < 4) {
        fprintf(stderr, "game SEED SECONDS SAVE_FILE [DATA_DIRECTORY]\n");
        exit(2);
    }
    signal(SIGTERM, host_stopped);
    atexit(host_end);           /* a game may have an entry to leave it */
    struct sigaction divided;
    memset(&divided, 0, sizeof(divided));
    divided.sa_sigaction = host_divided;
    divided.sa_flags = SA_SIGINFO;
    sigaction(SIGFPE, &divided, NULL);
    host_key_state = strtoul(arguments[1], NULL, 10) * 2654435761u;
    host_end_ms = strtoul(arguments[2], NULL, 10) * 1000;
    host_save_name = arguments[3];
    if (count > 4)
        host_data = arguments[4];
}

/* Returns whether there was a save file of just this size */
static inline int host_load(void *data, size_t size)
{
    FILE *file = fopen(host_save_name, "rb");
    host_save = data;
    host_save_size = size;
    if (!file)
        return 0;
    int complete = fread(data, 1, size, file) == size;
    fclose(file);
    return complete;
}

static void host_end(void)
{
    FILE *file = host_save ? fopen(host_save_name, "wb") : NULL;
    if (file) {
        fwrite(host_save, 1, host_save_size, file);
        fclose(file);
    }
    fprintf(stderr, "HOST END after %lu s\n", host_ms / 1000);
    _exit(0);
}

static void host_wait(unsigned long ms)
{
    host_ms += ms;
    if (host_ms > host_end_ms)
        host_end();
}

/* The game's clock, which a game may also watch until it has gone on */
static inline unsigned long host_now(void)
{
    static unsigned long last_ms;
    static int calls;
    if (last_ms != host_ms)
        calls = 0;
    else if (++calls > 1000) {
        host_wait(1);
        calls = 0;
    }
    return last_ms = host_ms;
}

/* The PC's memory, which knows the end of each block, but no more of it than the
 * game has on a player: there it would get NULL */
static size_t host_allocated;

static inline void *host_allocate(size_t size, size_t limit)
{
    host_allocated += size + 8;
    if (host_allocated > limit) {
        fprintf(stderr, "out of memory: %zu of %zu bytes\n", host_allocated, limit);
        exit(3);
    }
    return calloc(1, size ? size : 1);
}

static inline void host_release(void *block)
{
    if (block)
        host_allocated -= malloc_usable_size(block) + 8;
    free(block);
}

static inline unsigned host_random(void)
{
    host_key_state = host_key_state * 1103515245 + 12345;
    return host_key_state >> 8 & 0x7fffff;
}

/* The keys held now: mostly one for a moment, now and then two, none, or one
 * for up to two seconds */
static unsigned host_keys(void)
{
    static unsigned long until, last_ms;
    static unsigned keys;
    static int calls;

    /* a game that waits for a key without waiting for time */
    if (last_ms != host_ms)
        calls = 0;
    else if (++calls > 50) {
        host_wait(10);
        calls = 0;
    }
    last_ms = host_ms;
    if (host_ms < until)
        return keys;

    unsigned arrow = 1u << host_random() % 4;
    unsigned what = host_random() % 17;
    keys = what < 5 ? arrow : what < 8 ? HOST_A : what < 10 ? HOST_B :
           what < 12 ? arrow | HOST_A : what < 13 ? arrow | HOST_B :
           what < 14 ? HOST_A | HOST_B : what < 15 ? HOST_C : 0;
    until = host_ms + (host_random() % 4 ? 60 + host_random() % 150
                                         : 300 + host_random() % 1500);
    return keys;
}
#endif
