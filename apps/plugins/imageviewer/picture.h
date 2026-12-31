/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The picture on the screen: loading it, how far it is zoomed in and which
 * part shows. The decoders do the rest (image_decoder.h). */
#ifndef IMAGEVIEWER_PICTURE_H
#define IMAGEVIEWER_PICTURE_H

#include "lib/ui/ui_rect.h"
#include "image_decoder.h"

enum picture_state
{
    PICTURE_CLOSED,
    PICTURE_WORKING,            /* call picture_work() */
    PICTURE_READY,
    PICTURE_NEEDS_MEMORY,       /* picture_stop_music() may help */
    PICTURE_TOO_LARGE,
    PICTURE_FAILED,
};

/* Called now and then during picture_work(), in thousandths. True: stop, and
 * leave the picture as it is, still to be worked on. */
typedef bool (*picture_progress_function)(int permille);

/* Asks for a picture in a file of its own, or for one inside a music file. */
void picture_open(const char *path);
void picture_open_inside(const char *path, int offset, int size, enum image_type type);
/* Does what was asked for: loading or scaling. It blocks. */
void picture_work(picture_progress_function progress);
/* Forgets the picture and gives back all memory. */
void picture_close(void);
enum picture_state picture_state(void);
void picture_stop_music(void);
/* The music's memory is in use: it can't play until picture_close(). */
bool picture_uses_music_memory(void);

/* Its own size in pixels. */
int picture_width(void);
int picture_height(void);

/* Zoom level 0 fits the screen; each next one is about twice as large. */
int picture_zoom(void);
int picture_zoom_levels(void);
/* What is at x, y on the screen stays there. */
void picture_set_zoom(int level, int x, int y);
/* Moves the part that shows; false if it can't go further. */
bool picture_pan(int right, int down);

/* Ticks until the next frame of a moving picture; 0: it is still. */
int picture_frame_delay(void);
void picture_next_frame(void);

/* Draws it on the whole screen, as far as the clip lets it. */
void picture_draw(void);

#endif
