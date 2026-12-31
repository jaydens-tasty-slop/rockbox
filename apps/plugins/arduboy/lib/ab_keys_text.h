#ifndef AB_KEYS_TEXT_H
#define AB_KEYS_TEXT_H

#include "config.h"

/* Words of a game's text that the names of the keys (lib/game_keys.h) alone
 * don't make right */
#ifdef HAVE_GAME_KEYS
#define AB_KEYS_TEXT(keys, game) game
#else
#define AB_KEYS_TEXT(keys, game) keys
#endif
/* the pause menu's line where its chord is one of the game's too (AB_HELP is
 * ab_glue.h's: the pad's own help has its menu key) */
#define AB_HELP_LONG_MENU(why) \
    AB_HELP(AB_KEYS_TEXT("Hold Select + Up for 1 s: pause menu (" why ").", \
                         "Hold Center: pause menu."), "")

#endif
