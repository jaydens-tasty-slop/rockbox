/* Scripted input for the YP3 uisimulator (LD_PRELOAD; see simrun.sh).
 *
 * Wraps SDL_WaitEvent, which the sim's gui_message_loop() blocks in, and
 * returns key events from the script in $SIMKEYS between real events.
 * Tokens, space separated, run one after the other:
 *   KEYS[+MS]  press the keys together, hold MS ms (default 80), release,
 *              then 120 ms gap. KEYS: U D L R S (Select), P (Space) and
 *              H (Insert) for other targets' sims, e.g. S, SR+400
 *   wMS        wait MS ms
 *   shot       screendump (F5) -> simdisk/dump*.bmp
 *   q          quit the sim
 *   @X,Y[+MS]  a finger at (X, Y) for MS ms (default 80)
 *   @X,Y-X2,Y2[+MS]  a drag, MS ms long (default 200)
 * $SIMKEYS_DELAY: ms after the first SDL_WaitEvent before the script
 * starts (default 4000, for boot).
 *
 *   gcc -shared -fPIC -O2 $(sdl2-config --cflags) simkeys.c -o simkeys.so -ldl
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#define MAX_STEPS 4096
#define MAX_KEYS 5

struct step {
    Uint32 at;              /* ms after script start */
    Uint32 type;            /* SDL_KEYDOWN, SDL_KEYUP or SDL_QUIT */
    SDL_Keycode key;
    int x, y;
};

static struct step steps[MAX_STEPS];
static int nsteps, next;
static Uint32 start;
static int (*real_wait_timeout)(SDL_Event *, int);

static SDL_Keycode keycode(char c)
{
    switch (c) {
    case 'U': return SDLK_UP;
    case 'D': return SDLK_DOWN;
    case 'L': return SDLK_LEFT;
    case 'R': return SDLK_RIGHT;
    case 'S': return SDLK_RETURN;
    case 'P': return SDLK_SPACE;    /* Select or Play on other sims */
    case 'B': return SDLK_BACKSPACE;
    case 'M': return SDLK_m;
    case 'H': return SDLK_INSERT;   /* Home or Menu on other sims */
    default: return 0;
    }
}

static void add(Uint32 at, Uint32 type, SDL_Keycode key)
{
    if (nsteps < MAX_STEPS)
        steps[nsteps++] = (struct step){ at, type, key, 0, 0 };
}

static void add_mouse(Uint32 at, Uint32 type, int x, int y)
{
    if (nsteps < MAX_STEPS)
        steps[nsteps++] = (struct step){ at, type, 0, x, y };
}

static void parse(const char *script)
{
    char *s = strdup(script), *save, *tok;
    Uint32 t = 0;
    for (tok = strtok_r(s, " \t\n", &save); tok; tok = strtok_r(NULL, " \t\n", &save)) {
        if (tok[0] == 'w' && tok[1] >= '0' && tok[1] <= '9') {
            t += strtoul(tok + 1, NULL, 10);
        } else if (!strcmp(tok, "shot")) {
            add(t, SDL_KEYDOWN, SDLK_F5);
            add(t + 20, SDL_KEYUP, SDLK_F5);
            t += 200;
        } else if (tok[0] == '@') {
            int x, y, x2, y2, ms = 0;
            char *plus = strchr(tok, '+');
            if (plus) ms = atoi(plus + 1);
            int n = sscanf(tok, "@%d,%d-%d,%d", &x, &y, &x2, &y2);
            if (!ms) ms = n == 4 ? 200 : 80;
            add_mouse(t, SDL_MOUSEBUTTONDOWN, x, y);
            if (n == 4) {
                for (int i = 1; i <= 10; i++)
                    add_mouse(t + ms * i / 11, SDL_MOUSEMOTION,
                              x + (x2 - x) * i / 10, y + (y2 - y) * i / 10);
                x = x2; y = y2;
            }
            add_mouse(t + ms, SDL_MOUSEBUTTONUP, x, y);
            t += ms + 120;
        } else if (!strcmp(tok, "q")) {
            add(t, SDL_QUIT, 0);
        } else {
            SDL_Keycode keys[MAX_KEYS];
            int n = 0;
            const char *p = tok;
            for (; *p && *p != '+' && n < MAX_KEYS; p++) {
                keys[n] = keycode(*p);
                if (!keys[n]) {
                    fprintf(stderr, "simkeys: bad token '%s'\n", tok);
                    exit(2);
                }
                n++;
            }
            Uint32 hold = *p == '+' ? strtoul(p + 1, NULL, 10) : 80;
            for (int i = 0; i < n; i++)
                add(t + i * 10, SDL_KEYDOWN, keys[i]);
            for (int i = 0; i < n; i++)
                add(t + hold + i * 10, SDL_KEYUP, keys[i]);
            t += hold + 10 * n + 120;
        }
    }
    free(s);
}

int SDL_WaitEvent(SDL_Event *event)
{
    if (!real_wait_timeout) {
        const char *script = getenv("SIMKEYS"), *delay = getenv("SIMKEYS_DELAY");
        real_wait_timeout = dlsym(RTLD_NEXT, "SDL_WaitEventTimeout");
        if (script)
            parse(script);
        start = SDL_GetTicks() + (delay ? strtoul(delay, NULL, 10) : 4000);
    }
    for (;;) {
        Uint32 now = SDL_GetTicks();
        if (next < nsteps && (Sint32)(now - start - steps[next].at) >= 0) {
            struct step *st = &steps[next++];
            memset(event, 0, sizeof(*event));
            event->type = st->type;
            event->common.timestamp = now;
            if (st->type == SDL_MOUSEMOTION) {
                event->motion.state = SDL_BUTTON(1);
                event->motion.x = st->x;
                event->motion.y = st->y;
            } else if (st->type == SDL_MOUSEBUTTONDOWN || st->type == SDL_MOUSEBUTTONUP) {
                event->button.button = SDL_BUTTON_LEFT;
                event->button.x = st->x;
                event->button.y = st->y;
            } else if (st->type != SDL_QUIT) {
                event->key.state = st->type == SDL_KEYDOWN ? SDL_PRESSED : SDL_RELEASED;
                event->key.keysym.sym = st->key;
            }
            return 1;
        }
        int r = real_wait_timeout(event, 10);
        if (r)
            return r;
    }
}
