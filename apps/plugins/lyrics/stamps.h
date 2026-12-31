/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Time stamps as .lrc files write them: [mm:ss], [mm:ss.xx], [mm:ss.xxx],
 * and the same in < > for a word. */
#ifndef LYRICS_STAMPS_H
#define LYRICS_STAMPS_H

#include <stdbool.h>
#include <stdint.h>

#define STAMP_TEXT 16               /* room for one, written */

struct stamp {
    int32_t time;                   /* ms */
    int length;                     /* bytes, with the brackets */
    int decimals;                   /* 0, 2 or 3 digits after the seconds */
};

/* Is there a stamp at the start of `text`? */
bool stamp_read(const char *text, int length, char bracket,
                struct stamp *stamp);
/* A stamp for a line or a word anywhere: either bracket */
bool stamp_read_any(const char *text, int length, struct stamp *stamp);
/* Returns the length written, without the 0 at its end. `stamp->length` is
 * not used. */
int stamp_write(char text[STAMP_TEXT], char bracket,
                const struct stamp *stamp);

/* Exactly `count` digits, or -1 */
int digits_read(const char *text, int count);
void digits_write(char *text, int value, int count);

#endif
