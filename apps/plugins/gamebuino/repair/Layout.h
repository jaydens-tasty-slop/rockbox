/*
 * Bumble Bots Re-Pair, a Gamebuino game
 *
 * Where things go on the player's screen. The game was made for 160 by 128
 * pixels, with the tray, score, lives and time in one line above the grid.
 * Here, on a tall screen, the tray has a line of its own below the grid.
 */

#ifndef LAYOUT_INCLUDED
#define LAYOUT_INCLUDED

#include "gb_glue.h"

// The widest grid is nine tiles, 117 pixels
constexpr int displayScale = LCD_WIDTH / 120;
constexpr int displayW = LCD_WIDTH / displayScale;
constexpr int centerX = displayW / 2;

#ifdef HAVE_ONSCREEN_PAD
// Played by touch, on the whole screen
constexpr int displayH = LCD_HEIGHT / displayScale;
#else
// Leaves a line for the keys
constexpr int displayH = (LCD_HEIGHT - 18) / displayScale;
#endif

constexpr int statusH = 15;
constexpr int gridH = 8 * 13;
constexpr int gap = (displayH - statusH - gridH - 15) / 3;

#ifdef LCD_CORNER_RADIUS
constexpr int statusX = 10;
#else
constexpr int statusX = 1;
#endif
constexpr int statusY = gap;
constexpr int gridY = statusY + statusH + gap;
constexpr int trayY = gridY + gridH + 2;

// The title screen is 128 high
constexpr int titleY = (displayH - 128) / 2;

// Beside the tray, for touch
constexpr int touchButtonW = 32;
constexpr int touchButtonH = 17;
constexpr int touchButtonY = trayY - 2;

#endif
