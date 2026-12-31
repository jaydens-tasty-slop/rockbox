/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sim_values.h"
#include "powermgmt.h"

#define VALUES_FILE PLUGIN_DATA_DIR "/playerinfo_sim.txt"

static int read_number(int fd)
{
    char line[16];

    return rb->read_line(fd, line, sizeof(line)) > 0 ? rb->atoi(line) : -1;
}

void sim_battery_reading(struct battery_reading *reading)
{
    int fd = rb->open(VALUES_FILE, O_RDONLY);

    *reading = (struct battery_reading){ 82, 4020, 440, BATTERY_IN_USE };
    if (fd < 0)
        return;
    reading->percent = read_number(fd);
    reading->millivolts = read_number(fd);
    reading->minutes_left = read_number(fd);
    int state = read_number(fd);
    reading->state = MAX(state, 0);
    rb->close(fd);
}

/* An hour and a half: on the charger for twenty minutes, then in use, with
 * the noise a real one has */
const unsigned short *sim_battery_history(void)
{
    static unsigned short history[POWER_HISTORY_LEN];
    const int minutes = 90, charged_for = 20;

    for (int age = 0; age < minutes; age++) {
        int minute = minutes - age;
        int noise = (minute * 7919) % 11 - 5;
        history[age] = minute < charged_for
            ? 3950 + minute * 9 + noise
            : 4090 - (minute - charged_for) * 1 + noise;
    }
    return history;
}

struct card_space sim_card_space(void)
{
    const uint64_t megabyte = 1024 * 1024;

    return (struct card_space){ 240 * megabyte, 88 * megabyte };
}
