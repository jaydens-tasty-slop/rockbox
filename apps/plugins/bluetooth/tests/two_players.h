/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Two players as two processes, for the tests */
#ifndef TWO_PLAYERS_H
#define TWO_PLAYERS_H

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "player_link.h"

#define CHECK(what) do { if (!(what)) { \
    printf("  %s:%d: %s\n", role, __LINE__, #what); _exit(1); } } while (0)

static const char *role;
static const struct player_link_api *const link_api = &player_link;

static void sleep_ms(int ms)
{
    struct timespec t = { ms / 1000, ms % 1000 * 1000000L };
    nanosleep(&t, NULL);
}

static long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

static pid_t start(const char *name, void (*player)(void))
{
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0)
    {
        role = name;
        player();
        link_api->close();
        CHECK(link_api->state() == PLAYER_LINK_CLOSED);
        fflush(stdout);
        _exit(0);
    }
    return pid;
}

static int run(const char *what, const char *name1, void (*player1)(void),
               const char *name2, void (*player2)(void))
{
    char directory[] = "/tmp/rockbox-link-test-XXXXXX";
    int status, failed = 0;

    setenv("ROCKBOX_LINK_DIR", mkdtemp(directory), 1);
    start(name1, player1);
    start(name2, player2);
    while (wait(&status) > 0)
        failed |= status != 0;
    failed |= rmdir(directory) != 0;    /* close() leaves nothing behind */
    printf("%s %s\n", failed ? "FAILED" : "ok    ", what);
    return failed;
}

#endif
