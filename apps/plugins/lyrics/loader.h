/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The lyrics on the screen: found, read into memory, and where they came
 * from. */
#ifndef LYRICS_LOADER_H
#define LYRICS_LOADER_H

#include "finder.h"
#include "lyrics.h"
#include "parse.h"
#include "song.h"

enum loading { LOADING, LOADING_DONE, LOADING_FOUND_NOTHING };

struct source {
    char path[MAX_PATH];                /* the lyrics' file, or the song's */
    bool is_tag;                        /* they are in the song's tag */
    enum file_type type;                /* of a file */
    enum text_format format;            /* what is in it */
    char title[80], artist[80];         /* the song's, which may be over by
                                         * the time they are saved */
};

extern struct lyrics lyrics;
extern struct source lyrics_source;

/* `memory` for the lyrics, aligned, and loader_work_memory() bytes that may
 * be used for something else between two calls of this file or save.c */
size_t loader_work_memory(void);
void loader_init(void *memory, size_t size, void *work_memory);
/* It is free for other use until something is loaded */
void *loader_memory(size_t *size);
/* Find the lyrics of `song`, bit by bit in loader_step() */
void loader_start(void);
/* A file that the user picked */
void loader_start_file(const char *path);
/* The same lyrics again: the file or a setting has changed */
void loader_reload(void);
/* true: the state changed */
bool loader_step(void);
enum loading loader_state(void);

/* For reading a file, here and in save.c */
struct text_reader *loader_open_text(int file);
struct text_input file_input(int *file);

#endif
