/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "accounts.h"
#include "otp_code.h"
#include "lib/ui/ui_files.h"

#define ACCOUNTS_FILE PLUGIN_APPS_DATA_DIR "/otp.dat"
#define ASIDE_FORMAT  PLUGIN_APPS_DATA_DIR "/otp-damaged-%d.dat"
#define MOST_ASIDE    9        /* each is looked for on the card */

#define MAGIC "OTP1"
struct file_header { char magic[4]; int32_t zone; };

_Static_assert(sizeof(struct file_header) == 8 &&
               offsetof(struct account, is_timed) == 50 &&
               offsetof(struct account, counter_or_period) == 56 &&
               offsetof(struct account, digits) == 64 &&
               offsetof(struct account, secret) == 68 &&
               offsetof(struct account, secret_length) == 324 &&
               sizeof(struct account) == 328,
               "the layout of the file has changed");

struct accounts accounts;

/* What was last read or written: another file isn't written over */
static struct ui_file_print known;

/* ---- reading ---- */

static enum accounts_state read_records(int file)
{
    int room = accounts.most * sizeof(struct account);
    int length = rb->read(file, accounts.of, room);
    char next;

    if (length < 0)
        return ACCOUNTS_UNREADABLE;
    accounts.count = length / (int)sizeof(struct account);
    for (int i = 0; i < accounts.count; i++)
        accounts.of[i].name[NAME_SIZE - 1] = '\0';
    if (length % sizeof(struct account))
        return ACCOUNTS_DAMAGED;
    if (length < room)
        return ACCOUNTS_READY;

    length = rb->read(file, &next, 1);
    return length < 0 ? ACCOUNTS_UNREADABLE
         : length > 0 ? ACCOUNTS_TOO_MANY : ACCOUNTS_READY;
}

static enum accounts_state read_open_file(int file)
{
    struct file_header header;
    int length = rb->read(file, &header, sizeof(header));

    if (length < 0)
        return ACCOUNTS_UNREADABLE;
    if (length != sizeof(header) ||
        rb->memcmp(header.magic, MAGIC, sizeof(header.magic)))
        return ACCOUNTS_DAMAGED;
    accounts.zone = header.zone;
    return read_records(file);
}

static enum accounts_state read_file(const char *path)
{
    int file = rb->open(path, O_RDONLY);
    enum accounts_state state;

    accounts.count = 0;
    if (file < 0)
        return ACCOUNTS_UNREADABLE;
    state = read_open_file(file);
    rb->close(file);
    if (state == ACCOUNTS_UNREADABLE)
        accounts.count = 0;
    return state;
}

void accounts_reload(void)
{
    enum ui_file_recovery recovery = ui_file_try_recover(ACCOUNTS_FILE);
    enum ui_file_state state = ui_file_check(ACCOUNTS_FILE, &known);

    accounts.count = 0;
    accounts.zone = 0;
    accounts.has_file = state != UI_FILE_MISSING;
    if (recovery == UI_FILE_INCOMPLETE || state == UI_FILE_FAILS)
        accounts.state = ACCOUNTS_UNREADABLE;
    else if (state == UI_FILE_MISSING)
        accounts.state = recovery == UI_FILE_WHOLE ? ACCOUNTS_READY
                                                   : ACCOUNTS_UNREADABLE;
    else
        accounts.state = read_file(ACCOUNTS_FILE);
    if (recovery == UI_FILE_UNSURE && accounts.state != ACCOUNTS_UNREADABLE)
        accounts.state = ACCOUNTS_CARD_FAULT;
}

void accounts_load(void *memory, size_t size)
{
    ALIGN_BUFFER(memory, size, _Alignof(struct account));
    accounts.of = memory;
    accounts.most = size / sizeof(struct account);
    accounts_reload();
}

/* ---- writing ---- */

static struct file_header current_header(void)
{
    struct file_header header = { .zone = accounts.zone };

    memcpy(header.magic, MAGIC, sizeof(header.magic));
    return header;
}

static int records_size(void)
{
    return accounts.count * sizeof(struct account);
}

static struct ui_file_print current_print(void)
{
    struct file_header header = current_header();
    struct ui_file_print print = UI_FILE_EMPTY;

    ui_file_add(&print, &header, sizeof(header));
    ui_file_add(&print, accounts.of, records_size());
    return print;
}

static enum accounts_result write_file(void)
{
    struct file_header header = current_header();

    if (!ui_file_begin(ACCOUNTS_FILE))
        return ACCOUNTS_NOT_SAVED;
    ui_file_write(&header, sizeof(header));
    ui_file_write(accounts.of, records_size());
    switch (ui_file_finish(true)) {
    case UI_FILE_SAVED:
        known = current_print();
        accounts.has_file = true;
        return ACCOUNTS_SAVED;
    case UI_FILE_HALF_SAVED:
        return ACCOUNTS_HALF_SAVED;
    default:
        return ACCOUNTS_NOT_SAVED;
    }
}

/* May the file be written? A computer may have had the card since it was
 * read. Where the file is gone, what is in memory is all there is. */
static enum accounts_result check_file(void)
{
    struct ui_file_print found;

    if (accounts.state != ACCOUNTS_READY)
        return ACCOUNTS_READ_ONLY;
    /* the last save may have failed halfway */
    if (!ui_file_recover(ACCOUNTS_FILE))
        return ACCOUNTS_NOT_SAVED;
    switch (ui_file_check(ACCOUNTS_FILE, &found)) {
    case UI_FILE_MISSING:
        return ACCOUNTS_SAVED;
    case UI_FILE_READ:
        return accounts.has_file && ui_file_is_same(found, known)
             ? ACCOUNTS_SAVED : ACCOUNTS_CHANGED_OUTSIDE;
    default:
        return ACCOUNTS_NOT_SAVED;
    }
}

static enum accounts_result save(void)
{
    enum accounts_result result = check_file();

    return result == ACCOUNTS_SAVED ? write_file() : result;
}

/* Once a change that wasn't saved has been taken back */
static enum accounts_result finish(enum accounts_result result)
{
    if (result == ACCOUNTS_CHANGED_OUTSIDE)
        accounts_reload();
    return result;
}

/* ---- damaged files that were set aside ---- */

/* Is there one of that number? Finishes it if that was cut off. */
static bool find_aside(char path[MAX_PATH], int number)
{
    rb->snprintf(path, MAX_PATH, ASIDE_FORMAT, number);
    ui_file_recover(path);
    return !ui_file_is_missing(path);
}

/* false: there is no name left, or the copy failed */
static bool copy_aside(char path[MAX_PATH])
{
    char part[256];
    int number = 1, file, length = -1;

    do {
        if (number > MOST_ASIDE)
            return false;
    } while (find_aside(path, number++));

    if (!ui_file_begin(path))
        return false;
    file = rb->open(ACCOUNTS_FILE, O_RDONLY);
    if (file >= 0) {
        while ((length = rb->read(file, part, sizeof(part))) > 0)
            ui_file_write(part, length);
        rb->close(file);
    }
    return ui_file_finish(length == 0) == UI_FILE_SAVED &&
           ui_file_holds(path, known);
}

enum accounts_result accounts_set_damaged_aside(void)
{
    char path[MAX_PATH];
    enum accounts_result result;

    if (accounts.state != ACCOUNTS_DAMAGED)
        return ACCOUNTS_READ_ONLY;
    if (!ui_file_holds(ACCOUNTS_FILE, known))
        return finish(ACCOUNTS_CHANGED_OUTSIDE);
    if (!copy_aside(path))
        return ACCOUNTS_NOT_SAVED;
    result = write_file();
    if (result == ACCOUNTS_SAVED)
        accounts.state = ACCOUNTS_READY;
    /* half saved, the damaged one may still be written over */
    else if (result == ACCOUNTS_NOT_SAVED &&
             ui_file_holds(ACCOUNTS_FILE, known))
        rb->remove(path);
    return result;
}

bool accounts_have_aside(void)
{
    char path[MAX_PATH];

    for (int i = 1; i <= MOST_ASIDE; i++)
        if (find_aside(path, i))
            return true;
    return false;
}

bool accounts_remove_aside(void)
{
    char path[MAX_PATH];

    for (int i = 1; i <= MOST_ASIDE; i++)
        if (find_aside(path, i) && rb->remove(path) < 0)
            return false;
    return true;
}

/* ---- what is on the card for certain ---- */

bool accounts_are_on_card(void)
{
    return accounts.state == ACCOUNTS_READY && accounts.has_file &&
           ui_file_holds(ACCOUNTS_FILE, current_print());
}

bool accounts_read_saved(int index, struct account *account)
{
    off_t place = sizeof(struct file_header) +
                  index * (off_t)sizeof(struct account);
    int file = rb->open(ACCOUNTS_FILE, O_RDONLY);
    bool is_read;

    if (file < 0)
        return false;
    is_read = rb->lseek(file, place, SEEK_SET) == place &&
              rb->read(file, account, sizeof(*account)) ==
              (ssize_t)sizeof(*account);
    rb->close(file);
    return is_read;
}

/* ---- one account ---- */

uint32_t account_period(const struct account *account)
{
    /* otp.c wrote only 32 bits of it on the players */
    return account->counter_or_period;
}

bool account_is_usable(const struct account *account)
{
    return account->secret_length > 0 &&
           account->secret_length <= SECRET_SIZE &&
           account->digits > 0 && account->digits <= MOST_DIGITS &&
           (!account->is_timed || (account_period(account) > 0 &&
                                   account_period(account) <= MOST_PERIOD));
}

int accounts_find(const char *name)
{
    for (int i = 0; i < accounts.count; i++)
        if (!rb->strcmp(accounts.of[i].name, name))
            return i;
    return -1;
}

/* ---- changes ---- */

bool accounts_append(const struct account *account)
{
    if (accounts.count >= accounts.most)
        return false;
    accounts.of[accounts.count++] = *account;
    return true;
}

enum accounts_result accounts_save_added(int count_before)
{
    enum accounts_result result = save();

    if (result != ACCOUNTS_SAVED)
        accounts.count = count_before;
    return finish(result);
}

enum accounts_result accounts_add(const struct account *account)
{
    int before = accounts.count;

    if (!accounts_append(account))
        return ACCOUNTS_FULL;
    return accounts_save_added(before);
}

/* An account that is moved, or as it was before a change */
static struct account spare;

static enum accounts_result save_changed(int index)
{
    enum accounts_result result = save();

    if (result != ACCOUNTS_SAVED)
        accounts.of[index] = spare;
    return finish(result);
}

enum accounts_result accounts_replace(int index,
                                      const struct account *account)
{
    spare = accounts.of[index];
    accounts.of[index] = *account;
    return save_changed(index);
}

/* Move one account to another place; those between make room */
static void move_account(int from, int to)
{
    int step = from < to ? 1 : -1;

    spare = accounts.of[from];
    for (int i = from; i != to; i += step)
        accounts.of[i] = accounts.of[i + step];
    accounts.of[to] = spare;
}

enum accounts_result accounts_remove(int index)
{
    int last = accounts.count - 1;
    enum accounts_result result;

    /* it stays in memory behind the others until they are saved */
    move_account(index, last);
    accounts.count--;
    result = save();
    if (result != ACCOUNTS_SAVED) {
        accounts.count++;
        move_account(last, index);
    }
    return finish(result);
}

enum accounts_result accounts_remove_all(void)
{
    int before = accounts.count;
    enum accounts_result result;

    accounts.count = 0;
    result = save();
    if (result != ACCOUNTS_SAVED)
        accounts.count = before;
    return finish(result);
}

enum accounts_result accounts_swap(int index, int other)
{
    enum accounts_result result;

    move_account(index, other);
    result = save();
    if (result != ACCOUNTS_SAVED)
        move_account(other, index);
    return finish(result);
}

enum accounts_result accounts_set_zone(int32_t zone)
{
    int32_t before = accounts.zone;
    enum accounts_result result;

    accounts.zone = zone;
    result = save();
    if (result != ACCOUNTS_SAVED)
        accounts.zone = before;
    return finish(result);
}

enum accounts_result accounts_use_counter(int index, int *code)
{
    struct account *account = &accounts.of[index];
    enum accounts_result result;

    *code = hotp_code(account->secret, account->secret_length,
                      account->counter_or_period, account->digits);
    spare = *account;
    account->counter_or_period++;
    result = save_changed(index);
    if (result != ACCOUNTS_SAVED)
        *code = -1;
    return result;
}
