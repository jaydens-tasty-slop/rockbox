/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the tests give the viewer in place of a player's files. */
#ifndef WAVEVIEW_TEST_SUPPORT_H
#define WAVEVIEW_TEST_SUPPORT_H

#include "../overview.h"
#include "../view.h"

struct memory_file {
    uint8_t *bytes;
    uint32_t size;
    int fails_after;                    /* reads until the card is gone;
                                         * -1: never */
};
struct wave_source memory_source(struct memory_file *file);

/* Appends to a file being made; the caller has made room */
void put_text(struct memory_file *file, const char *text);
void put_number(struct memory_file *file, uint32_t value, int bytes);
/* The header of a plain file with `data` bytes of samples to come */
void put_header(struct memory_file *file, int tag, int channels, int rate,
                int bits, uint32_t data);

/* Read all, checking on the way that it ends */
void read_everything(struct overview *overview, const struct wave *wave,
                     const struct wave_source *source);
/* Is a column what its frames say, one by one? Stops the program if not. */
void check_columns(const struct overview *overview, const struct wave *wave,
                   const struct memory_file *file);

#endif
