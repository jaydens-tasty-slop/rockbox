/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Saving a file so that a power cut at any moment leaves the old one or the
 * new one, complete. No screen is needed for it.
 *
 * What is to be saved is first written beside the file, under its name with
 * UI_FILE_UNFINISHED behind it, with a checksum at the end, and read back.
 * Only then is the file itself written over. If the power goes during that,
 * ui_file_recover() does it again from the copy. Nothing is renamed: a cut in
 * rename() can leave two files of one name, or two names for the same data.
 *
 * At most two files are open at once, the one that is read meanwhile too: with
 * music, its playlist and a theme's fonts a player has few left.
 *
 * After such a cut the player should start the app once before a computer
 * changes the file. ui_file_recover() keeps the changed file only if its size
 * is not between those of the old and the new one; else it can't tell it from
 * one that is half written, and puts the copy over it.
 *
 * Call ui_file_recover() at the start for each file, before reading it, or
 * ui_file_try_recover() to show a file also when the card has a fault. */
#ifndef UI_FILES_H
#define UI_FILES_H

#include "plugin.h"

#define UI_FILE_UNFINISHED ".saving"

/* Finish or forget a save that was cut off. false: the card doesn't let it;
 * the file may be incomplete, and can't be saved. */
bool ui_file_recover(const char *path);

/* The same, and what is left if it can't. Only a WHOLE file may be written. */
enum ui_file_recovery {
    UI_FILE_WHOLE,
    UI_FILE_UNSURE,             /* the card doesn't tell if a save was cut
                                 * off: most likely none was. Show the file if
                                 * it opens, but say that the card has a
                                 * fault. */
    UI_FILE_INCOMPLETE,         /* a copy waits, so the file may be half
                                 * written: don't show it. Once a computer has
                                 * repaired the card this can complete it. */
};
enum ui_file_recovery ui_file_try_recover(const char *path);

enum ui_file_result {
    UI_FILE_SAVED,
    UI_FILE_NOT_SAVED,          /* the file is as it was, and stays so */
    UI_FILE_HALF_SAVED,         /* the card failed while the file was written
                                 * over. It may be incomplete until
                                 * ui_file_recover() completes the new one:
                                 * don't read it before, and don't undo what
                                 * belongs to this save. Don't promise it to
                                 * the user: if the card lost the copy too,
                                 * the old one stays. */
};

/* All that the file is to hold. Writes nothing if it holds that already. */
enum ui_file_result ui_file_save(const char *path, const void *data,
                                 size_t size);

/* The same in pieces, for one file at a time; the old one can be opened and
 * read meanwhile, but must be closed before ui_file_finish(). `path` has to
 * last until then. After a ui_file_begin() that returned true there must be a
 * ui_file_finish(), with false to give up. ui_file_begin() leaves a file
 * alone that is half saved: ui_file_is_half_saved() tells. */
bool ui_file_begin(const char *path);
bool ui_file_write(const void *data, size_t size);
enum ui_file_result ui_file_finish(bool is_complete);

/* Does ui_file_recover() have something to complete? */
bool ui_file_is_half_saved(const char *path);

/* Is there surely no such file? file_exists() says "no" too when the card
 * fails for a moment: don't start a new file, or an empty list, on its word. */
bool ui_file_is_missing(const char *path);

/* What a file holds, to compare it later without keeping a copy */
struct ui_file_print { uint32_t size, checksum; };
#define UI_FILE_EMPTY ((struct ui_file_print){ 0, 0xffffffff })

void ui_file_add(struct ui_file_print *print, const void *data, size_t size);
bool ui_file_is_same(struct ui_file_print a, struct ui_file_print b);

enum ui_file_state { UI_FILE_READ, UI_FILE_MISSING, UI_FILE_FAILS };
enum ui_file_state ui_file_check(const char *path,
                                 struct ui_file_print *print);
bool ui_file_holds(const char *path, struct ui_file_print wanted);

#endif
