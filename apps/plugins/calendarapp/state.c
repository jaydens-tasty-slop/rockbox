/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "state.h"
#include "lib/configfile.h"

#define SETTINGS_FILE "calendar.cfg"

struct settings settings;
static struct settings saved;

/* The file has no negative numbers */
#define MOST_OFFSET (15 * 60)
static int offset_in_file;

static const struct configdata entries[] = {
    { TYPE_INT, 0, 6, { .int_p = &settings.first_weekday },
      "first wday", NULL },
    { TYPE_INT, 0, 1, { .int_p = &settings.week_numbers },
      "week numbers", NULL },
    { TYPE_INT, 0, 1, { .int_p = &settings.zone_is_set },
      "time zone set", NULL },
    { TYPE_INT, 0, 2 * MOST_OFFSET, { .int_p = &offset_in_file },
      "minutes from utc plus 900", NULL },
    { TYPE_INT, 0, SUMMER_CHOICES - 1, { .int_p = &settings.summer_time },
      "summer time", NULL },
    { TYPE_INT, 0, 1, { .int_p = &settings.opens_agenda }, "agenda", NULL },
    { TYPE_INT, FIRST_DAY, LAST_DAY, { .int_p = &settings.last_day },
      "last day", NULL },
};

void state_load(void)
{
    offset_in_file = MOST_OFFSET;
    configfile_load(SETTINGS_FILE, entries, ARRAYLEN(entries), 0);
    settings.zone_offset = offset_in_file - MOST_OFFSET;
    saved = settings;
}

void state_save(void)
{
    if (!memcmp(&saved, &settings, sizeof(saved)))
        return;
    offset_in_file = settings.zone_offset + MOST_OFFSET;
    configfile_save(SETTINGS_FILE, entries, ARRAYLEN(entries), 0);
    saved = settings;
}

struct zone settings_zone(void)
{
    return (struct zone){ settings.zone_is_set, settings.zone_offset,
                          settings.summer_time };
}
