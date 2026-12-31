/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "screens.h"
#undef HAVE_PLUGIN_REPAIRS              /* as every published version did */
#undef KEYBOX_FILE
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../keybox.c"
#undef KEYBOX_FILE
#undef BLOCK_SIZE
#undef MAX_ENTRIES
#include "old_keybox.h"

#define PATH "/keybox.dat"

static void begin(const char *password)
{
    static const struct input none[1];

    set_inputs(none);
    memset(&pw_list, 0, sizeof(pw_list));
    memset(buffer, 0, sizeof(buffer));
    init_ll();
    strlcpy(master_pw, password, sizeof(master_pw));
    hash_pw(&pwhash);
}

void old_save(const char *password, const struct vault_entry *entries, int count)
{
    int file;

    begin(password);
    for (int i = 0; i < count; i++) {
        struct pw_entry *entry = &pw_list.entries[i];

        strcpy(entry->title, entries[i].title);
        strcpy(entry->name, entries[i].user);
        strcpy(entry->password, entries[i].password);
        entry->used = true;
        entry->next = i + 1 < count ? entry + 1 : NULL;
    }
    pw_list.num_entries = count;
    file = open(PATH, O_WRONLY | O_CREAT | O_TRUNC);
    write_output(file);
    close(file);
}

int old_load(const char *password, struct vault_entry entries[MOST_ENTRIES])
{
    const struct pw_entry *entry;
    int file = open(PATH, O_RDONLY);

    begin(password);
    bytes_read = read(file, buffer, sizeof(buffer));
    close(file);
    if (parse_buffer())
        return -1;
    entry = pw_list.first.next;
    for (int i = 0; i < pw_list.num_entries; i++, entry = entry->next) {
        strcpy(entries[i].title, entry->title);
        strcpy(entries[i].user, entry->name);
        strcpy(entries[i].password, entry->password);
    }
    return pw_list.num_entries;
}
