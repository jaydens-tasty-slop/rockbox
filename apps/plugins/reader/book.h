/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
/* The open book: where the reader is in it, and getting around. No drawing. */
#ifndef READER_BOOK_H
#define READER_BOOK_H

#include "epub.h"
#include "layout.h"
#include "plain_text.h"
#include "trail.h"
#include "words.h"

enum book_state
{
    BOOK_CLOSED,
    BOOK_OPENING,                   /* call book_work() */
    BOOK_READING,
    BOOK_SHOWS_PICTURE,             /* leave for the image viewer: book_picture() */
    BOOK_FAILED,                    /* see book_problem() */
    BOOK_STOPPED                    /* the watch function said so */
};

/* How pages look. */
struct book_format
{
    int width;
    int height;
    int line_gap;
    bool justify;
};

/* Starts opening the book at the place it was left. */
void book_open(const char *path);
void book_close(void);              /* save the place first */
/* False if the card couldn't take the place. */
bool book_save(void);
/* Closes what a page at rest doesn't need. */
void book_rest(void);
enum book_state book_state(void);
const char *book_problem(void);
/* Does the long part of opening a book or chapter. It blocks, so the screen
 * shows that it is busy first. A book takes two calls: after the first it
 * is known, and wants a format. */
void book_work(void);
bool book_is_known(void);
/* Can the files that the book needs still be opened? Fonts, the theme and the
 * music keep some open, and the player has few. */
bool book_has_room(void);
/* Called again and again while book_work() is busy, with how much of the
 * chapter is done in thousandths (-1: not known). False stops the work. */
typedef bool (*book_watch_function)(int permille);
void book_set_watch(book_watch_function function);

const char *book_title(void);
const char *book_path(void);
/* The path of something kept about this book, such as its bookmarks. */
void book_data_path(char *path, size_t size, const char *kind);
/* A place in the whole book, in thousandths. */
int book_progress(void);

/* Lays the page out again at the same place. */
void book_set_format(const struct book_format *format);
const struct layout_page *book_page(void);
/* The text of the page's lines, piece by piece. A piece is too big for the
 * stack: there is memory for one while a page is open. */
struct layout_run *book_run_memory(void);
bool book_next_run(const struct layout_line *line, struct layout_cursor *cursor,
                   struct layout_run *run);

/* The words the page starts with, as many as fit. */
void book_page_text(char *text, size_t size);

/* False at the end of the book, or its start. */
bool book_next_page(void);
bool book_previous_page(void);
void book_go_to_progress(int thousandths);

/* Another way to read a plain text file gives its text another size, and
 * offsets move along with it. */
struct book_place book_place(void);
uint32_t book_text_size(void);      /* of the chapter that is open */
void book_go_to_place(struct book_place place);

/* How a plain text file is read; an epub knows itself. */
bool book_is_plain_text(void);
bool book_is_as_it_is(void);
/* The card failed, or the file is damaged: the text ends too soon for now. */
bool book_is_cut(void);
struct text_options book_text_options(void);
/* Reads the file again. */
void book_set_text_options(struct text_options options);

/* The next word from the place, which moves there; the page doesn't. False at
 * the chapter's end. */
void book_start_words(void);
bool book_next_word(struct word *word);
void book_previous_sentence(void);
/* False at the end of the book. */
bool book_next_chapter(void);

/* Contents. A book without any gets one line for each of its parts. */
/* Of the memory that unpacks a chapter, BOOK_ROWS_SIZE bytes. A screen may keep
 * its rows there while it shows: opening or moving in a book overwrites them. */
#define BOOK_ROWS_SIZE 14336
void *book_rows_memory(void);
/* Two records for recent_add(), while a page is open. */
struct recent_book *book_moving_records(void);

int book_contents_count(void);
/* The links on the page, by where their text starts: see links.h. */
bool book_next_link(uint32_t *at);
bool book_find_link(int x, int y, int reach, uint32_t *at);
void book_link_text(uint32_t at, char *text, int size);
/* False if it leads out of the book. */
bool book_follow_link(uint32_t at);
/* Is it a link to a picture? Its file is unpacked by book_work(), which goes
 * back to the page if it can't be. */
bool book_link_is_picture(uint32_t at);
void book_open_picture(uint32_t at);
const char *book_picture(void);
/* Deletes the file. */
void book_forget_picture(void);
/* Back to the page with the link that was followed last. Going back a page does
 * so too, from the page that the link led to. False if there is none, or once
 * the reader has read on for long. */
bool book_can_return(void);
bool book_return(void);
/* A note is only looked at: the place that is saved stays in the text. */
bool book_is_in_note(void);

bool book_contents_line(int index, struct epub_contents *line);
int book_contents_here(void);
void book_go_to_contents(int index);

#endif
