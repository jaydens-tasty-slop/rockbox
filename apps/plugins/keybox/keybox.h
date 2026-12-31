/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How the screens of Keybox open each other, and what they share. */
#ifndef KEYBOX_H
#define KEYBOX_H

#include "crypt.h"
#include "vault.h"
#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/keybox.h"

/* One of these is at the bottom of the stack */
extern const struct ui_screen start_screen;     /* no list, or a damaged one */
extern const struct ui_screen unlock_screen;
extern const struct ui_screen list_screen;

/* What fits the file on the card; it looks */
const struct ui_screen *screen_for_file(void);
/* All others close, and this one is at the bottom */
void show_at_bottom(const struct ui_screen *screen);
/* Forget all that was opened, and ask for the password again */
void lock_now(void);

/* Each of these puts its screen on top */
void password_open_new(void);           /* for a new file */
void password_open_change(void);
/* Over an entry with unsaved changes, which it leads back to */
void password_open_again(void);
bool password_is_asked_again(void);
void entry_open(int index);
/* Its title; an entry of the old Keybox may have none */
const char *entry_name(int index);
void edit_open(int index);
void edit_open_new(void);

bool edit_has_changes(void);
/* ui_edit_text(), but it closes for a computer: it can show a password */
bool type_in_rockbox(char *text, size_t size);
/* Wipe what was typed */
void password_forget(void);
void edit_forget(void);

/* The menu of a screen, with `entries` first; returns the one chosen, or
 * -1 */
int keybox_menu(const char *const *entries, int count);
/* For screens with nothing of their own in the menu. true: it was that */
bool plain_menu_event(const struct ui_event *event);
void ask_reset(void);

/* Can the list be changed at all? Says so if not. */
bool may_change(void);
/* Before a change is saved: asks if the file is damaged */
bool may_save(void);
/* Says what went wrong, if anything did. true: the list has the change. If a
 * computer changed the file, it locks. */
bool is_done(enum vault_result result);

#endif
