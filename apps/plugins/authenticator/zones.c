/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "zones.h"

#define AT(hours, minutes) ((hours) * 60 + (minutes))
#define BEHIND(hours, minutes) (-AT(hours, minutes))

const struct zone zones[ZONE_COUNT] = {
    { BEHIND(12, 0), NULL, NULL },
    { BEHIND(11, 0), NULL, NULL },
    { BEHIND(10, 0), "HAST", "HAST" },
    { BEHIND(9, 30), NULL, NULL },
    { BEHIND(9, 0), "AKST, HADT", "AKST" },
    { BEHIND(8, 0), "PST, AKDT", "PST" },
    { BEHIND(7, 0), "MST, PDT", "MST" },
    { BEHIND(6, 0), "CST, MDT", "CST" },
    { BEHIND(5, 0), "EST, CDT", "EST" },
    { BEHIND(4, 0), "AST, EDT", "AST" },
    { BEHIND(3, 30), "NST", "NST" },
    { BEHIND(3, 0), "ADT", "ADT" },
    { BEHIND(2, 30), "NDT", "NDT" },
    { BEHIND(2, 0), NULL, NULL },
    { BEHIND(1, 0), NULL, NULL },
    { 0, "GMT, WET", "GMT" },
    { AT(1, 0), "CET, BST", "CET" },
    { AT(2, 0), "EET, CEST", "EET" },
    { AT(3, 0), "MSK, EEST", "MSK" },
    { AT(3, 30), NULL, NULL },
    { AT(4, 0), NULL, NULL },
    { AT(4, 30), NULL, NULL },
    { AT(5, 0), NULL, NULL },
    { AT(5, 30), "IST", "IST" },
    { AT(5, 45), NULL, NULL },
    { AT(6, 0), NULL, NULL },
    { AT(6, 30), NULL, NULL },
    { AT(7, 0), NULL, NULL },
    { AT(8, 0), "AWST", "AWST" },
    { AT(8, 30), NULL, NULL },
    { AT(8, 45), NULL, NULL },
    { AT(9, 0), "JST, KST", "JST" },
    { AT(9, 30), "ACST", "ACST" },
    { AT(10, 0), "AEST", "AEST" },
    { AT(10, 30), "ACDT", "ACDT" },
    { AT(11, 0), "AEDT", "AEDT" },
    { AT(12, 0), "NZST", "NZST" },
    { AT(12, 45), NULL, NULL },
    { AT(13, 0), "NZDT", "NZDT" },
    { AT(14, 0), NULL, NULL },
};

void format_zone(char text[ZONE_TEXT], int32_t seconds)
{
    int minutes = abs((int)seconds) / 60;

    if (minutes == 0)
        rb->strlcpy(text, "UTC", ZONE_TEXT);
    else
        rb->snprintf(text, ZONE_TEXT, "UTC%c%d:%02d", seconds < 0 ? '-' : '+',
                     minutes / 60, minutes % 60);
}

int zone_index(int32_t seconds)
{
    for (int i = 0; i < ZONE_COUNT; i++)
        if (zones[i].minutes * 60 == seconds)
            return i;
    return -1;
}

int zone_meant_by_old(int32_t seconds)
{
    for (int i = 0; i < ZONE_COUNT; i++) {
        int minutes = -zones[i].minutes % 60;
        if (zones[i].minutes < 0 && minutes > 0 &&
            (zones[i].minutes + 2 * minutes) * 60 == seconds)
            return i;
    }
    return -1;
}
