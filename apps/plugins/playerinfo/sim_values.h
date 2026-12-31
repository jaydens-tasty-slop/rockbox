/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Simulators only: a battery to look at. The simulator's own runs up and
 * down in minutes and keeps no history. "playerinfo_sim.txt" beside the
 * plugin's data can hold four numbers in lines of their own: percent,
 * millivolts, minutes left and state (enum battery_state). */
#ifndef PLAYERINFO_SIM_VALUES_H
#define PLAYERINFO_SIM_VALUES_H

#include "battery.h"
#include "hardware.h"

void sim_battery_reading(struct battery_reading *reading);
const unsigned short *sim_battery_history(void);
/* A card of a size to fit what is on it, not the PC's disk */
struct card_space sim_card_space(void);

#endif
