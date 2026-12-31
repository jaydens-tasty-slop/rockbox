/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "settings_report.h"

static int default_number(const struct settings_list *setting)
{
    if (setting->flags & F_DEF_ISFUNC)
        return setting->default_val.func();
    return setting->default_val.int_;
}

/* As the core decides what to write to a .cfg file. A sound setting's
 * default is the sound driver's, which a plugin can't ask for: those are
 * always listed. */
static bool is_changed(const struct settings_list *setting)
{
    if (!setting->cfg_name ||
        (setting->flags & (F_DEPRECATED | F_RESUMESETTING)))
        return false;
    switch (setting->flags & F_T_MASK) {
    case F_T_CUSTOM:
        return setting->custom_setting->is_changed(setting->setting,
                                              setting->default_val.custom);
    case F_T_INT:
    case F_T_UINT:
        return (setting->flags & F_T_SOUND) ||
               *(int *)setting->setting != default_number(setting);
    case F_T_BOOL:
        return *(bool *)setting->setting != setting->default_val.bool_;
    case F_T_CHARPTR:
    case F_T_UCHARPTR:
        return rb->strcmp(setting->setting, setting->default_val.charptr) != 0;
    default:
        return false;
    }
}

int settings_changed_count(void)
{
    int total, count = 0;
    const struct settings_list *settings = rb->get_settings_list(&total);

    for (int i = 0; i < total; i++)
        if (is_changed(&settings[i]) && !(settings[i].flags & F_T_SOUND))
            count++;
    return count;
}

/* The names of a setting's values, "off,on,auto", or NULL */
static const char *value_names(const struct settings_list *setting)
{
    if ((setting->flags & F_BOOL_SETTING) == F_BOOL_SETTING)
        return setting->bool_setting->cfg_vals;
    if (setting->flags & F_CHOICE_SETTING)
        return setting->choice_setting->cfg_vals;
    if (setting->flags & F_TABLE_SETTING)
        return setting->table_setting->cfg_vals;
    if (setting->flags & F_HAS_CFGVALS)
        return setting->cfg_vals;
    return NULL;
}

/* Name number `index` of a list with commas; false: it hasn't that many */
static bool copy_name(char *text, size_t size, const char *names, int index)
{
    while (names && index > 0) {
        names = rb->strchr(names, ',');
        if (names)
            names++;
        index--;
    }
    if (!names || index < 0)
        return false;

    const char *comma = rb->strchr(names, ',');
    size_t length = comma ? (size_t)(comma - names) : rb->strlen(names);
    rb->strlcpy(text, names, MIN(size, length + 1));
    return true;
}

static void describe_number(const struct settings_list *setting, char *text,
                            size_t size)
{
    int value = *(int *)setting->setting;

    if (setting->flags & F_RGB)
        rb->snprintf(text, size, "%06x", (unsigned)value);
    else if ((setting->flags & F_TABLE_SETTING) ||
             !copy_name(text, size, value_names(setting), value))
        rb->snprintf(text, size, "%d", value);
}

static void write_setting(int fd, const struct settings_list *setting)
{
    char text[MAX_PATH] = "";
    const char *value = text;

    switch (setting->flags & F_T_MASK) {
    case F_T_CUSTOM:
        value = setting->custom_setting->write_to_cfg(setting->setting, text,
                                                      sizeof(text));
        break;
    case F_T_BOOL:
        value = *(bool *)setting->setting ? "on" : "off";
        break;
    case F_T_CHARPTR:
    case F_T_UCHARPTR:
        value = setting->setting;
        break;
    default:
        describe_number(setting, text, sizeof(text));
        break;
    }
    rb->fdprintf(fd, "%s: %s\n", setting->cfg_name, value);
}

void settings_report_write(int fd)
{
    int total;
    const struct settings_list *settings = rb->get_settings_list(&total);

    for (int i = 0; i < total; i++)
        if (is_changed(&settings[i]))
            write_setting(fd, &settings[i]);
}
