/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Keys and touches for a simulator while it runs (LD_PRELOAD; two_players.py):
 * lines from the FIFO $SIMLIVE, each an SDL event at once:
 *   d KEYCODE | u KEYCODE    a key goes down or up (SDL keycodes)
 *   D X Y | M X Y | U X Y    a finger comes down, moves, lifts
 *   q                        quit */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <SDL.h>

static int fifo = -2;
static char line[64];
static int length;

/* A whole line in `line`, or false */
static int next_line(void)
{
    char c;

    if (fifo == -2)
        fifo = open(getenv("SIMLIVE"), O_RDWR | O_NONBLOCK);
    while (read(fifo, &c, 1) == 1) {
        if (c == '\n') {
            line[length] = '\0';
            length = 0;
            return 1;
        }
        if (length < (int)sizeof(line) - 1)
            line[length++] = c;
    }
    return 0;
}

static int to_event(SDL_Event *event)
{
    int a = 0, b = 0;
    char what = line[0];

    sscanf(line + 1, "%d %d", &a, &b);
    memset(event, 0, sizeof(*event));
    event->common.timestamp = SDL_GetTicks();
    switch (what) {
    case 'd':
    case 'u':
        event->type = what == 'd' ? SDL_KEYDOWN : SDL_KEYUP;
        event->key.state = what == 'd' ? SDL_PRESSED : SDL_RELEASED;
        event->key.keysym.sym = a;
        return 1;
    case 'D':
    case 'U':
        event->type = what == 'D' ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        event->button.button = SDL_BUTTON_LEFT;
        event->button.x = a;
        event->button.y = b;
        return 1;
    case 'M':
        event->type = SDL_MOUSEMOTION;
        event->motion.state = SDL_BUTTON(1);
        event->motion.x = a;
        event->motion.y = b;
        return 1;
    case 'q':
        event->type = SDL_QUIT;
        return 1;
    }
    return 0;
}

int SDL_WaitEvent(SDL_Event *event)
{
    static int (*wait_timeout)(SDL_Event *, int);

    if (!wait_timeout)
        wait_timeout = dlsym(RTLD_NEXT, "SDL_WaitEventTimeout");
    for (;;) {
        if (next_line() && to_event(event))
            return 1;
        if (wait_timeout(event, 5))
            return 1;
    }
}
