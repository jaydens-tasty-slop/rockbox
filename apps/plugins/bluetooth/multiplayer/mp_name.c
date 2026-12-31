/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "mp_name.h"
#include "player_link.h"
#include "lib/player_name.h"

#define NAME_FILE PLUGIN_DATA_DIR "/player_name.txt"

static char name[PLAYER_LINK_NAME_MAX];

static void trim(char *text)
{
    int length = rb->strlen(text);

    while (length > 0 && (unsigned char)text[length - 1] <= ' ')
        text[--length] = '\0';
}

const char *mp_name(void)
{
    int file;

    if (name[0])
        return name;
    file = rb->open(NAME_FILE, O_RDONLY);
    if (file >= 0)
    {
        rb->read_line(file, name, sizeof(name));
        rb->close(file);
        trim(name);
    }
    if (!name[0])
        player_name(name, sizeof(name));
    return name;
}

bool mp_name_edit(void)
{
    char edited[PLAYER_LINK_NAME_MAX];
    int file;

    rb->strlcpy(edited, mp_name(), sizeof(edited));
    if (rb->kbd_input(edited, sizeof(edited), NULL) < 0)
        return false;
    trim(edited);
    if (!edited[0] || rb->strcmp(edited, name) == 0)
        return false;
    rb->strlcpy(name, edited, sizeof(name));
    file = rb->open(NAME_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (file >= 0)
    {
        rb->write(file, name, rb->strlen(name));
        rb->close(file);
    }
    return true;
}
