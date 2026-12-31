/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "theme_colors.h"

/* the roles' names in a theme's file */
static const char *const names[TC_ROLES] = {
    [TC_BACKGROUND]   = "background",
    [TC_SURFACE]      = "surface",
    [TC_SURFACE_HIGH] = "surface high",
    [TC_OUTLINE]      = "outline",
    [TC_TEXT]         = "text",
    [TC_TEXT_DIM]     = "text dim",
    [TC_ACCENT]       = "accent",
    [TC_POSITIVE]     = "positive",
    [TC_NEGATIVE]     = "negative",
    [TC_ON_ACCENT]    = "on accent",
};

static void set_role(struct theme_colors *tc, enum theme_role role,
                     uint32_t rgb)
{
    tc->rgb[role] = rgb;
    tc->set |= 1u << role;
}

static uint32_t setting_rgb(unsigned colour)
{
    return RGB_UNPACK_RED(colour) << 16 | RGB_UNPACK_GREEN(colour) << 8 |
           RGB_UNPACK_BLUE(colour);
}

/* six hex digits; false if s is anything else */
static bool parse_rgb(const char *s, uint32_t *rgb)
{
    uint32_t v = 0;

    if (rb->strlen(s) != 6)
        return false;
    for (; *s; s++) {
        int c = *s | 0x20;
        if (c >= '0' && c <= '9')
            c -= '0';
        else if (c >= 'a' && c <= 'f')
            c -= 'a' - 10;
        else
            return false;
        v = v << 4 | c;
    }
    *rgb = v;
    return true;
}

static void load_file(struct theme_colors *tc)
{
    char buf[MAX_PATH], *name, *value;
    uint32_t rgb;

    rb->snprintf(buf, sizeof(buf), WPS_DIR "/%s/plugin_colors.txt",
                 (const char *)rb->global_settings->sbs_file);
    int fd = rb->open(buf, O_RDONLY);
    if (fd < 0)
        return;
    while (rb->read_line(fd, buf, sizeof(buf)) > 0) {
        if (!rb->settings_parseline(buf, &name, &value) ||
            !parse_rgb(value, &rgb))
            continue;
        for (int i = 0; i < TC_ROLES; i++)
            if (!rb->strcasecmp(name, names[i]))
                set_role(tc, i, rgb);
    }
    rb->close(fd);
}

void theme_colors_load(struct theme_colors *tc)
{
    const struct user_settings *s = rb->global_settings;

    rb->memset(tc, 0, sizeof(*tc));
    set_role(tc, TC_BACKGROUND, setting_rgb(s->bg_color));
    set_role(tc, TC_TEXT, setting_rgb(s->fg_color));
#ifdef HAVE_SKIN_FX
    set_role(tc, TC_ACCENT, setting_rgb(s->accent_color));
#else
    set_role(tc, TC_ACCENT, setting_rgb(s->lss_color)); /* the selector's */
#endif
    load_file(tc);
}
