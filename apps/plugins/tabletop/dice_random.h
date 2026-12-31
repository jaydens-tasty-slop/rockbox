/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Fair random numbers. Plain C. */
#ifndef DICE_RANDOM_H
#define DICE_RANDOM_H

#include <stdbool.h>
#include <stdint.h>

/* Start from things that differ between starts: each call adds another */
void random_stir(uint32_t something);

uint32_t random_word(void);
/* low..high, each as likely as the others */
int random_between(int low, int high);

/* What random_between() makes of one random word: 0..count-1 in *number.
 * false: the word is one of the few left over when all words are shared out
 * among the numbers, and another must be drawn. */
bool random_share(uint32_t word, uint32_t count, uint32_t *number);

#endif
