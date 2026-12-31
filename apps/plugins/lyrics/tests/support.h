/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the tests give the parsers in place of a player's files. */
#ifndef LYRICS_TEST_SUPPORT_H
#define LYRICS_TEST_SUPPORT_H

#include "../retime.h"
#include "../tag_lyrics.h"

struct memory_file {
    const char *bytes;
    int size, position;
    int largest_read;               /* 0: as asked */
};

struct text_input memory_input(struct memory_file *file);
struct tag_file memory_tag_file(struct memory_file *file);

struct memory_output { char *bytes; int size, room; };
struct text_output memory_output(struct memory_output *output);

/* Stands in for the player's codepage */
int decode_latin1(const char *bytes, int length, char *utf8, int size);

/* The lyrics hold together, whatever was read; stops the program if not */
void check_lyrics(const struct lyrics *lyrics);

#endif
