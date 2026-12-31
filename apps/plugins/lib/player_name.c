/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "player_name.h"

char *player_name(char *text, size_t size)
{
#ifdef YP3_SL6801   /* one build for several players */
    rb->strlcpy(text, yp3_board_name(rb->yp3_board()), size);
#else
    char *space;

    rb->strlcpy(text, MODEL_NAME, size);
    space = rb->strchr(text, ' ');
    if (space)
        *space = '\0';
#endif
    return text;
}
