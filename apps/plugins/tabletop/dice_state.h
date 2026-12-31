/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Dice keeps in its file */
#ifndef DICE_STATE_H
#define DICE_STATE_H

#include "plugin.h"
#include "dice_set.h"

#define MAX_SAVED_SETS 16
#define MAX_HISTORY    40

/* Pick a number: the ends it can be between */
#define LARGEST_NUMBER 999

/* The layout is the file's: a change needs a new STATE_VERSION */
struct dice_state {
    struct roll roll;           /* on the tray */
    uint16_t held;              /* a bit for each die */
    struct dice_set saved[MAX_SAVED_SETS];
    uint8_t saved_count;
    uint8_t history_count, history_next;
    struct roll history[MAX_HISTORY];   /* a ring */
    uint32_t seed;              /* another every time the app leaves */
    int16_t number_low, number_high;
    int16_t number_picked;      /* -1: none yet */
    uint16_t heads, tails;
    uint8_t coin_is_tails;
    uint8_t no_shaking;         /* a shake doesn't roll */
    uint8_t knows_holding;      /* the user has done it once */
};

extern struct dice_state state;

void state_load(void);
void state_save(void);

/* Another set on the tray, not rolled yet */
void state_use_set(const struct dice_set *set);

/* Where the set is among the saved ones, or -1 */
int saved_find(const struct dice_set *set);
/* false: there is no room */
bool saved_add(const struct dice_set *set);
void saved_remove(int index);

/* Roll what is on the tray but the dice held, and note it */
void state_roll(void);
/* 0 is the newest */
const struct roll *history_get(int age);
void history_clear(void);

#endif
