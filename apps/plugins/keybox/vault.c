/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The file: the salt, zeroes up to HASH_AT, and from there on encrypted: the
 * password's hash, title, user name and password of each entry, each with its
 * '\0', one more '\0' for the end, and what fills the last block. */
#include "vault.h"
#include "crypt.h"
#include "lib/ui/ui_files.h"

#define HASH_AT    8
#define ENTRIES_AT (HASH_AT + HASH_SIZE)
#define MOST_BYTES \
    ALIGN_UP(ENTRIES_AT + sizeof(vault.of) + 1, BLOCK_SIZE)

struct vault vault;

static char master_password[FIELD_SIZE];
static struct ui_file_print file_print; /* what the open file holds */
static uint8_t image[MOST_BYTES];       /* the file, while it is read or
                                         * written */

/* ---- reading ---- */

/* The file's size, 0 without one, or -1: the card doesn't tell */
static int file_size(void)
{
    int file, size;

    if (ui_file_is_missing(KEYBOX_FILE))
        return 0;
    file = rb->open(KEYBOX_FILE, O_RDONLY);
    if (file < 0)
        return -1;
    size = rb->ffilesize(file);
    rb->close(file);
    return size;
}

enum vault_file vault_look(void)
{
    enum ui_file_recovery found = ui_file_try_recover(KEYBOX_FILE);
    int size;

    vault.is_read_only = found != UI_FILE_WHOLE;
    if (found == UI_FILE_INCOMPLETE)
        return FILE_UNREADABLE;
    size = file_size();
    if (size < 0)
        return FILE_UNREADABLE;
    if (size == 0)
        return found == UI_FILE_WHOLE ? FILE_NONE : FILE_UNREADABLE;
    return size < ENTRIES_AT ? FILE_TOO_SHORT : FILE_LOCKED;
}

/* Into `image`. Returns its size, or -1. A card's fault can give other data
 * and no error, so it is read twice: what isn't shown is lost at the next
 * save. */
static int read_file(void)
{
    int size = file_size(), got, file;

    if (size < ENTRIES_AT)
        return -1;
    file = rb->open(KEYBOX_FILE, O_RDONLY);
    if (file < 0)
        return -1;
    got = rb->read(file, image, sizeof(image));
    rb->close(file);
    if (got != MIN(size, (int)sizeof(image)))
        return -1;
    if (ui_file_check(KEYBOX_FILE, &file_print) != UI_FILE_READ)
        return -1;
    if (size == got) {
        struct ui_file_print print = UI_FILE_EMPTY;
        ui_file_add(&print, image, got);
        if (!ui_file_is_same(print, file_print))
            return -1;
    }
    return size;
}

/* The text at *at goes to `field`, and *at behind it. false: it isn't whole */
static bool take_field(char field[FIELD_SIZE], size_t *at, size_t end)
{
    size_t length = 0;

    while (*at + length < end && image[*at + length])
        length++;
    if (*at + length == end || length >= FIELD_SIZE)
        return false;
    rb->memcpy(field, image + *at, length + 1);
    *at += length + 1;
    return true;
}

/* In the file: the old Keybox takes an empty title for the list's end */
#define NO_TITLE "-"

/* false: the end is missing. An empty title is the list's end only in the
 * last block, where that always is; before it is an entry without one. */
static bool take_entries(size_t end)
{
    size_t at = ENTRIES_AT;

    while (at < end) {
        struct vault_entry *entry = &vault.of[vault.count];
        bool is_end = !image[at] && at + BLOCK_SIZE >= end;

        if (is_end || vault.count == MOST_ENTRIES)
            return is_end;
        if (!take_field(entry->title, &at, end) ||
            !take_field(entry->user, &at, end) ||
            !take_field(entry->password, &at, end)) {
            wipe(entry, sizeof(*entry));
            return false;
        }
        if (!rb->strcmp(entry->title, NO_TITLE))
            entry->title[0] = '\0';
        vault.count++;
    }
    return false;
}

enum vault_opening vault_open(const char *password)
{
    uint8_t hash[HASH_SIZE];
    int size = read_file();
    size_t end = MIN(MAX(size, 0), (int)sizeof(image)) / BLOCK_SIZE *
                 BLOCK_SIZE;
    bool is_right;

    if (size < 0) {
        wipe(image, sizeof(image));
        return VAULT_UNREADABLE;
    }
    decrypt(image + HASH_AT, end - HASH_AT, password, image);
    hash_password(hash, password);
    is_right = !rb->memcmp(hash, image + HASH_AT, HASH_SIZE);
    if (is_right) {
        vault.count = 0;
        vault.is_cut_off = !take_entries(end) || (size_t)size != end;
        vault.is_open = true;
        rb->strlcpy(master_password, password, sizeof(master_password));
    }
    wipe(hash, sizeof(hash));
    wipe(image, sizeof(image));
    return is_right ? VAULT_OPENED : VAULT_WRONG_PASSWORD;
}

void vault_lock(void)
{
    wipe(&vault, sizeof(vault));
    wipe(master_password, sizeof(master_password));
    wipe(image, sizeof(image));
    file_print = UI_FILE_EMPTY;
}

/* ---- writing ---- */

static uint8_t *put_field(uint8_t *to, const char *text)
{
    size_t size = rb->strlen(text) + 1;

    rb->memcpy(to, text, size);
    return to + size;
}

/* Into `image`; returns its size */
static size_t make_image(const char *password)
{
    uint8_t *at = image + ENTRIES_AT;
    uint32_t salt = rb->rand();
    size_t size;

    wipe(image, sizeof(image));
    rb->memcpy(image, &salt, SALT_SIZE);
    hash_password(image + HASH_AT, password);
    for (int i = 0; i < vault.count; i++) {
        const char *title = vault.of[i].title;

        at = put_field(at, title[0] ? title : NO_TITLE);
        at = put_field(at, vault.of[i].user);
        at = put_field(at, vault.of[i].password);
    }
    size = ALIGN_UP(at + 1 - image, BLOCK_SIZE);
    encrypt(image + HASH_AT, size - HASH_AT, password, image);
    return size;
}

static enum vault_result save(const char *password)
{
    enum ui_file_result result;
    size_t size;

    if (vault.is_read_only)
        return VAULT_READ_ONLY;
    if (vault.is_open && !ui_file_holds(KEYBOX_FILE, file_print))
        return VAULT_CHANGED_OUTSIDE;
    size = make_image(password);
    result = ui_file_save(KEYBOX_FILE, image, size);
    if (result == UI_FILE_NOT_SAVED)
        return VAULT_NOT_SAVED;

    file_print = UI_FILE_EMPTY;
    ui_file_add(&file_print, image, size);
    if (password != master_password)
        rb->strlcpy(master_password, password, sizeof(master_password));
    vault.is_open = true;
    vault.is_cut_off = false;
    vault.is_read_only = result == UI_FILE_HALF_SAVED;
    return vault.is_read_only ? VAULT_HALF_SAVED : VAULT_SAVED;
}

static bool is_kept(enum vault_result result)
{
    return result == VAULT_SAVED || result == VAULT_HALF_SAVED;
}

enum vault_result vault_create(const char *password)
{
    /* the file may have come since the look */
    enum vault_file file = vault_look();

    if (file != FILE_NONE)
        return file == FILE_UNREADABLE ? VAULT_READ_ONLY
                                       : VAULT_CHANGED_OUTSIDE;
    vault.count = 0;
    return save(password);
}

enum vault_result vault_add(const struct vault_entry *entry)
{
    enum vault_result result;

    if (!vault.is_open || vault.count >= MOST_TO_ADD)
        return VAULT_NOT_SAVED;
    vault.of[vault.count++] = *entry;
    result = save(master_password);
    if (!is_kept(result))
        wipe(&vault.of[--vault.count], sizeof(*entry));
    return result;
}

enum vault_result vault_replace(int index, const struct vault_entry *entry)
{
    struct vault_entry before;
    enum vault_result result;

    if (index >= vault.count)
        return VAULT_NOT_SAVED;
    before = vault.of[index];
    vault.of[index] = *entry;
    result = save(master_password);
    if (!is_kept(result))
        vault.of[index] = before;
    wipe(&before, sizeof(before));
    return result;
}

static void close_gap(int index)
{
    vault.count--;
    for (int i = index; i < vault.count; i++)
        vault.of[i] = vault.of[i + 1];
    wipe(&vault.of[vault.count], sizeof(vault.of[0]));
}

static void open_gap(int index)
{
    for (int i = vault.count; i > index; i--)
        vault.of[i] = vault.of[i - 1];
    vault.count++;
}

enum vault_result vault_remove(int index)
{
    struct vault_entry removed;
    enum vault_result result;

    if (index >= vault.count)
        return VAULT_NOT_SAVED;
    removed = vault.of[index];
    close_gap(index);
    result = save(master_password);
    if (!is_kept(result)) {
        open_gap(index);
        vault.of[index] = removed;
    }
    wipe(&removed, sizeof(removed));
    return result;
}

bool vault_has_password(const char *password)
{
    return !rb->strcmp(password, master_password);
}

enum vault_result vault_change_password(const char *password)
{
    return save(password);
}

bool vault_reset(void)
{
    /* completed first, or the copy of an unfinished save would bring the old
     * list back */
    bool is_gone = ui_file_recover(KEYBOX_FILE) &&
                   (rb->remove(KEYBOX_FILE) >= 0 ||
                    ui_file_is_missing(KEYBOX_FILE));

    if (is_gone)
        vault_lock();
    return is_gone;
}
