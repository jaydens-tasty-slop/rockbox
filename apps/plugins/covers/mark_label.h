/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a name goes under in a list of letters. */
#ifndef COVERS_MARK_LABEL_H
#define COVERS_MARK_LABEL_H

#include "plugin.h"

/* The letter a name begins with, a capital; one letter stands for all of a
 * script with thousands (Chinese, Korean), '#' for digits and signs. */
uint32_t mark_letter(const char *name);
/* The first letters of up to two words, into text[] */
void name_initials(const char *name, char *text, size_t size);

#endif
