/*
 * Bumble Bots, a Gamebuino game
 *
 * Where things go on the player's screen. The game was made for 80 by 64
 * pixels; here it takes as many whole-number scaled pixels as there are.
 */

#ifndef __LAYOUT_INCLUDED
#define __LAYOUT_INCLUDED

#include "gb_glue.h"

// The map is 128 wide
const int displayScale = LCD_WIDTH / 120;
const int displayW = LCD_WIDTH / displayScale;
const int displayH = GB_ROOM_H / displayScale < 112 ? GB_ROOM_H / displayScale : 112;

// The status line above the map: lives, score and time
#ifdef LCD_CORNER_RADIUS
const int statusX = 6;
#else
const int statusX = 1;
#endif

const int boardTop = 10;
const int boardCenterY = (boardTop + displayH) / 2;

#endif
