/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Lists of checksums, as md5sum on a computer writes and checks them: a line
 * for each file with its checksum, two spaces and its name. */
#ifndef FILETOOLS_HASH_LIST_H
#define FILETOOLS_HASH_LIST_H

#include "hash.h"

/* ---- reading a line ---- */

#define HASH_LINE_SIZE (MD5_STRING_LENGTH + MAX_PATH + 4)

struct hash_line {
    char hash[HASH_SIZE];
    const char *name;               /* in the line; "" if it has none */
};
/* false: it is no checksum line. The line is changed. */
bool hash_line_parse(char *line, struct hash_line *parsed);

/* ---- what a file should have ---- */

enum hash_known { HASH_UNKNOWN, HASH_SAME, HASH_DIFFERENT };
/* Look for the file in the lists beside it (song.mp3.md5, song.mp3.md5sum)
 * and beside its folder and those above it (Album.md5sum), and compare.
 * `list` gets the path of the one that has it. */
enum hash_known hash_compare(const char *path, const char *hash, char *list);

/* ---- checking a whole list ---- */

#define MAX_PROBLEMS 100

enum problem_kind { PROBLEM_DIFFERENT, PROBLEM_MISSING, PROBLEM_UNREADABLE };

struct list_check {
    char list[MAX_PATH];
    char path[MAX_PATH];            /* the file it is at */
    int size, position;             /* of the list, in bytes */
    int good, bad, other_lines;
    bool complete;
    struct { int position; uint8_t kind; } problems[MAX_PROBLEMS];
};
/* One runs at a time. false: the list can't be opened */
bool list_check_start(struct list_check *check, const char *list);
bool list_check_step(void);         /* false: finished */
void list_check_stop(void);
/* The path of a bad file, read from the list again */
bool list_check_problem(const struct list_check *check, int index,
                        char *path);

/* ---- writing a list for a folder ---- */

struct list_writer {
    char list[MAX_PATH];            /* the file it writes: Album.md5sum */
    int files, failed;
    uint64_t bytes;                 /* read */
    bool write_failed;
};
enum list_start { LIST_STARTED, LIST_EXISTS, LIST_FAILED };
enum list_start list_writer_start(struct list_writer *writer,
                                  const char *folder);
bool list_writer_step(void);        /* false: finished */
/* A list that isn't complete is taken away again */
void list_writer_stop(bool complete);

#endif
