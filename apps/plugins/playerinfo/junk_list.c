/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "junk_list.h"
#include "lib/ui/ui_files.h"

#define LIST_FILE   PLUGIN_APPS_DATA_DIR "/disktidy.config"
#define CHOICE_FILE PLUGIN_APPS_DATA_DIR "/disktidy_custom.config"

struct junk_type junk_types[JUNK_MAX_TYPES];
int junk_type_count;
static bool changed;
static bool is_unread;                  /* a file couldn't be read */

/* ---- loading ---- */

/* A group's title is written "< Windows >" */
static const char group_start[] = "< ", group_end[] = " >";

/* "Name/" is a folder, "< Name >" a group, "\#name" a name with a '#' */
static struct junk_type parse_type(const char *text)
{
    struct junk_type type = { .is_group = text[0] == '<' };

    if (*text == '\\')
        text++;
    if (type.is_group)
        text += MIN(rb->strlen(text), sizeof(group_start) - 1);
    rb->strlcpy(type.pattern, text, sizeof(type.pattern));

    int length = rb->strlen(type.pattern);
    int end_length = sizeof(group_end) - 1;
    if (type.is_group && length > end_length)
        type.pattern[length - end_length] = '\0';
    else if (length > 0 && type.pattern[length - 1] == '/') {
        type.is_folder = true;
        type.pattern[length - 1] = '\0';
    }
    return type;
}

/* Disk Tidy had two groups that stood for all the others */
static bool is_whole_list(const struct junk_type *type)
{
    return type->is_group && (rb->strcmp(type->pattern, "ALL") == 0 ||
                              rb->strcmp(type->pattern, "NONE") == 0);
}

/* A pattern of nothing but '*' would match the user's music */
static bool is_usable(const struct junk_type *type)
{
    if (type->pattern[0] == '\0' || is_whole_list(type))
        return false;
    return rb->strcmp(type->pattern, "*") != 0;
}

static int find_type(const struct junk_type *wanted)
{
    for (int i = 0; i < junk_type_count; i++)
        if (junk_types[i].is_folder == wanted->is_folder &&
            junk_types[i].is_group == wanted->is_group &&
            rb->strcmp(junk_types[i].pattern, wanted->pattern) == 0)
            return i;
    return -1;
}

static int end_of_group(int index)
{
    do
        index++;
    while (index < junk_type_count && !junk_types[index].is_group);
    return index;
}

/* Returns its index, or -1 with the list full */
static int insert_type(const struct junk_type *type, int index)
{
    if (junk_type_count == JUNK_MAX_TYPES)
        return -1;
    rb->memmove(&junk_types[index + 1], &junk_types[index],
                (junk_type_count - index) * sizeof(junk_types[0]));
    junk_types[index] = *type;
    junk_type_count++;
    return index;
}

/* The file's entry, in the list already or added at the end of `group` */
static int find_or_insert(const struct junk_type *type, int group)
{
    int index = find_type(type);

    if (index >= 0)
        return index;
    return insert_type(type, group < 0 || type->is_group
                             ? junk_type_count : end_of_group(group));
}

static void load_file(const char *file_name)
{
    char line[MAX_PATH], *name, *value;
    int fd = rb->open(file_name, O_RDONLY);
    int group = -1, length;

    if (fd < 0) {
        is_unread |= !ui_file_is_missing(file_name);
        return;
    }
    while ((length = rb->read_line(fd, line, sizeof(line))) > 0) {
        if (!rb->settings_parseline(line, &name, &value))
            continue;
        struct junk_type type = parse_type(name);
        if (!is_usable(&type))
            continue;
        int index = find_or_insert(&type, group);
        if (index < 0)
            break;
        if (type.is_group)
            group = index;
        else
            junk_types[index].wanted = rb->strcmp(value, "yes") == 0;
    }
    is_unread |= length < 0;
    rb->close(fd);
}

bool junk_list_load(void)
{
    is_unread = !ui_file_recover(CHOICE_FILE);
    junk_type_count = 0;
    changed = false;
    load_file(LIST_FILE);
    load_file(CHOICE_FILE);
    return junk_type_count > 0;
}

/* ---- saving ---- */

static void save_type(const struct junk_type *type)
{
    char line[MAX_PATH + 16];

    if (type->is_group)
        rb->snprintf(line, sizeof(line), "%s%s%s: no\n", group_start,
                     type->pattern, group_end);
    else
        rb->snprintf(line, sizeof(line), "%s%s%s: %s\n",
                     type->pattern[0] == '#' ? "\\" : "", type->pattern,
                     type->is_folder ? "/" : "", type->wanted ? "yes" : "no");
    ui_file_write(line, rb->strlen(line));
}

void junk_list_save(void)
{
    if (!changed || is_unread || !ui_file_recover(CHOICE_FILE) ||
        !ui_file_begin(CHOICE_FILE))
        return;
    for (int i = 0; i < junk_type_count; i++)
        save_type(&junk_types[i]);
    changed = ui_file_finish(true) != UI_FILE_SAVED;
}

/* ---- choosing ---- */

bool junk_list_is_wanted(int index)
{
    int end = end_of_group(index);

    if (!junk_types[index].is_group)
        return junk_types[index].wanted;
    for (int i = index + 1; i < end; i++)
        if (!junk_types[i].wanted)
            return false;
    return end > index + 1;
}

void junk_list_toggle(int index)
{
    bool wanted = !junk_list_is_wanted(index);
    int end = junk_types[index].is_group ? end_of_group(index) : index + 1;

    for (int i = index; i < end; i++)
        junk_types[i].wanted = wanted;
    changed = true;
}

int junk_list_count(bool wanted_only)
{
    int count = 0;

    for (int i = 0; i < junk_type_count; i++)
        if (!junk_types[i].is_group && (junk_types[i].wanted || !wanted_only))
            count++;
    return count;
}

/* ---- matching ---- */

static bool pattern_matches(const char *pattern, const char *name)
{
    const char *star = rb->strchr(pattern, '*');
    int length = rb->strlen(name);

    if (!star)
        return rb->strcmp(pattern, name) == 0;

    int before = star - pattern, after = rb->strlen(star + 1);
    /* 'ab*bc' does not match 'abc' */
    return length >= before + after &&
           rb->strncmp(pattern, name, before) == 0 &&
           rb->strcmp(star + 1, name + length - after) == 0;
}

bool junk_list_matches(const char *name, bool is_folder)
{
    for (int i = 0; i < junk_type_count; i++) {
        const struct junk_type *type = &junk_types[i];

        if (type->wanted && !type->is_group && type->is_folder == is_folder &&
            pattern_matches(type->pattern, name))
            return true;
    }
    return false;
}
