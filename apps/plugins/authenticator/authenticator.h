/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How the screens of Authenticator open each other, and what they share. */
#ifndef AUTHENTICATOR_H
#define AUTHENTICATOR_H

#include "accounts.h"
#include "zones.h"
#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/authenticator.h"

/* Always at the bottom of the stack */
extern const struct ui_screen list_screen;
/* In its place at first, if the zone may be wrong */
extern const struct ui_screen old_zone_screen;

/* Each of these puts its screen on top */
void account_open(int account);
void add_open(void);
void edit_open(int account);
void edit_open_new(void);
bool edit_may_leave(void);  /* asks if a new account would be lost */
void import_open(const char *path);
/* An account from a QR code: why it can't be added, as a long sentence, or
 * 0, and it's kept for found_open(). That shows it in place of the screen
 * on top, and asks. picture: the file the code is in, or NULL. */
ui_text_id found_read(char *text);
void found_open(const char *picture);
/* Is the code meant for an app like this one? */
bool found_is_meant(const char *text);
/* In Rockbox's file browser; false: none */
bool choose_file(char path[MAX_PATH]);
/* Looks for a QR code in a photo on the card */
void picture_open(const char *path);
/* Looks for one with the camera, on players that have one (scan/scan.h) */
void scan_open(void);
void time_open(void);
void zone_open(void);
void zone_open_at(int index);          /* -1: at UTC */
void set_clock_open(void);

/* The menu of a screen, with `entries` first; returns the one chosen, or
 * -1 */
int authenticator_menu(const char *title, const char *const *entries,
                       int count);
/* For screens with nothing of their own in the menu. true: it was that */
bool plain_menu_event(const char *title, const struct ui_event *event);

/* Says so if a change was not saved. If a computer changed the file, it goes
 * back to the list, since the accounts are others now. */
bool was_saved(enum accounts_result result);

/* "Site:user" in a name is shown as "Site" and "user"; without a site the
 * user is "" */
struct name_parts { char site[NAME_SIZE], user[NAME_SIZE]; };
void split_name(struct name_parts *parts, const char *name);

#define TIME_TEXT 16                    /* room for a time of day */
/* format_zone(), and for speech "UTC-7": "7:00" would be a time of day */
void write_zone(char text[ZONE_TEXT], int32_t seconds);

/* The first of two ways to say something, or the second, short one if there
 * is no room for it */
const char *text_that_fits(int width, const char *text,
                           const char *short_text);
/* Advice that can be left out: nothing if it doesn't all fit */
void draw_advice(struct rect r, const char *text);

#endif
