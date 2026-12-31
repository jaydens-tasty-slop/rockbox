/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What an app keeps from one visit to the next: a struct in a file, saved
 * with ui_files.h. If the card doesn't let it be read, the app starts without
 * it, but nothing is written over it either. */
#ifndef UI_SAVED_H
#define UI_SAVED_H

#include "ui_files.h"

/* Set the path, which has to last, and where the file's bytes go. The second
 * part is for a file that has something before or behind the struct. */
struct ui_saved {
    const char *path;
    struct { void *data; size_t size; } parts[2];
    bool is_unread;                     /* it may be whole, on the card */
    struct ui_file_print on_card;
};

/* false: there is no such file, or one of another size, or it couldn't be
 * read. The parts may be changed then: set the defaults. If it is true, see
 * whether what was read makes sense. */
bool ui_saved_load(struct ui_saved *saved);

/* Writes nothing if nothing has changed. UI_FILE_NOT_SAVED too if the file
 * is unread. */
enum ui_file_result ui_saved_store(struct ui_saved *saved);

/* The same for settings only, which aren't worth 2 KB more of code: a power
 * cut while they are written may lose them, and a file that couldn't be read
 * stays as it is. */
bool ui_saved_load_settings(struct ui_saved *saved);
void ui_saved_store_settings(struct ui_saved *saved);

/* For a file that was once saved as path + ending, then removed and that one
 * renamed: a power cut in between left only the copy, which is taken now. A
 * copy beside the file is removed. Before the file is loaded. */
void ui_saved_take_over(const char *path, const char *ending);

/* The app has set its defaults, and they needn't be written */
void ui_saved_is_unchanged(struct ui_saved *saved);

#endif
