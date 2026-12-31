/* SPDX-License-Identifier: GPL-2.0-or-later */
/* rockbox/cgl.c's place in a game built for a PC:
 * ../../testing/ported_games.make */
#include "../../testing/ported_games.h"
#include "plugin.h"

static const struct plugin_api api = {
    strlen, strchr, strcpy, strncpy, strcat, snprintf, vsnprintf,
};
const struct plugin_api *rb = &api;

#include "../lib/cglp.h"
#include "../lib/machineDependent.h"

void md_drawRect(float x, float y, float w, float h, unsigned char r,
                 unsigned char g, unsigned char b)
{
    (void)x; (void)y; (void)w; (void)h; (void)r; (void)g; (void)b;
}

void md_drawCharacter(unsigned char grid[CHARACTER_HEIGHT][CHARACTER_WIDTH][3],
                      float x, float y, int hash)
{
    static volatile unsigned char seen;  /* what is shown has to be readable */
    (void)x; (void)y; (void)hash;
    for (int row = 0; row < CHARACTER_HEIGHT; row++)
        for (int column = 0; column < CHARACTER_WIDTH; column++)
            seen = grid[row][column][0];
    (void)seen;
}

void md_clearView(unsigned char r, unsigned char g, unsigned char b) { (void)r; (void)g; (void)b; }
void md_clearScreen(unsigned char r, unsigned char g, unsigned char b) { (void)r; (void)g; (void)b; }
void md_playTone(float freq, float duration, float when) { (void)freq; (void)duration; (void)when; }
void md_stopTone(void) {}
float md_getAudioTime(void) { return host_ms / 1000.0f; }
void md_initView(int w, int h) { (void)w; (void)h; }
void md_consoleLog(char *msg) { (void)msg; }
unsigned int md_getSeed(void) { return host_random(); }

int main(int count, char **arguments)
{
    host_start(count, arguments);
    initGame();
    restartGame(1);             /* 0 is the library's own menu */
    for (unsigned long frame = 0;; frame++) {
        unsigned keys = host_keys();
        setButtonState(keys & HOST_LEFT, keys & HOST_RIGHT, keys & HOST_UP,
                       keys & HOST_DOWN, keys & HOST_B, keys & (HOST_A | HOST_C));
        updateFrame();
        host_wait(frame % 3 ? 17 : 16);
        if (isQuitToMenuRequested)
            restartGame(1);
    }
}
