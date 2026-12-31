/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Times and levels in words, with the signs of the player's language: for
 * draw() */
#ifndef WAVEVIEW_TEXTS_H
#define WAVEVIEW_TEXTS_H

#include "plugin.h"

#define TEXT_SIZE 32

/* 1:02:03.456, with so many digits after the point */
void text_time(char *text, uint32_t milliseconds, int decimals);
/* A level of 0..32768 in decibels below the loudest a file can hold */
void text_level(char *text, int level);

/* The time between two marks of a ruler: the shortest usual one that is at
 * least `milliseconds`, and the digits its marks need after the point */
uint32_t ruler_interval(uint32_t milliseconds, int *decimals);

#endif
