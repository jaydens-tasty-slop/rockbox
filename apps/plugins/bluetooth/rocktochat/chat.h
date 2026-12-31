/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the parts of Rocktochat have in common */
#ifndef ROCKTOCHAT_CHAT_H
#define ROCKTOCHAT_CHAT_H

#define TEXTS_FOR_rocktochat
#include "plugin.h"
#include "../multiplayer/mp_lobby.h"
#include "note.h"

#define CHAT_TICK_HZ    25

/* ---- note_draw.c ---- */
/* How much larger a note shows in that width: 1 or more */
int note_scale(int width);
struct rect note_rect(struct rect within);
void note_draw(struct rect r, const struct note *note, ui_color ink);

/* ---- chat_log.c: the notes so far, and the screen with them ---- */
extern const struct ui_screen chat_screen;
void chat_log_clear(void);
void chat_log_add(const struct note *note, bool mine);
void chat_log_they_draw(void);          /* they are at it just now */

/* ---- write_screen.c ---- */
extern const struct ui_screen write_screen;
void write_clear(void);
void write_on_copy(const struct note *note);

/* ---- outbox.c: one note at a time on its way ---- */
void outbox_clear(void);
bool outbox_is_busy(void);
void outbox_send(const struct note *note);
/* From every screen's tick: sends on, as far as the link takes it */
void outbox_poll(void);
void outbox_tell_drawing(void);
void chat_message(const uint8_t *data, int size);

#endif /* ROCKTOCHAT_CHAT_H */
