/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <errno.h>
#include "ui_files.h"

#define MISSING (-1)            /* there is no such file */
#define FAILS   (-2)            /* or the card doesn't let us know */

/* At the end of the copy. It is sealed if this is there and fits what comes
 * before it. */
struct seal {
    char magic[8];
    struct ui_file_print content;
    int32_t old_size;           /* of the file before, or MISSING */
};
static const char seal_magic[8] = "UiSaved";

static const char *target;

/* A piece of a file, or the copy's name: never both at once */
#define PART_SIZE 256
static char part[MAX_PATH];

/* The copy while it is written */
static int new_file;
static struct ui_file_print written;
static bool is_written, has_made_target;

/* ---- what a file holds ---- */

void ui_file_add(struct ui_file_print *print, const void *data, size_t size)
{
    print->checksum = rb->crc_32(data, size, print->checksum);
    print->size += size;
}

bool ui_file_is_same(struct ui_file_print a, struct ui_file_print b)
{
    return a.size == b.size && a.checksum == b.checksum;
}

/* From where it stands, at most `size` bytes. false: a read failed */
static bool add_up(int file, uint32_t size, struct ui_file_print *print)
{
    int length = 1;

    *print = UI_FILE_EMPTY;
    while (print->size < size && length > 0) {
        length = rb->read(file, part, MIN(size - print->size, PART_SIZE));
        if (length > 0)
            ui_file_add(print, part, length);
    }
    return length >= 0;
}

/* open() leaves no errno that tells. This leaves none, or ENOENT, unless the
 * folder couldn't be read. */
bool ui_file_is_missing(const char *path)
{
    errno = 0;
    return !rb->file_exists(path) && (errno == 0 || errno == ENOENT);
}

/* To read it. Else MISSING or FAILS */
static int open_file(const char *path)
{
    int file = rb->open(path, O_RDONLY);

    return file >= 0 ? file : ui_file_is_missing(path) ? MISSING : FAILS;
}

enum ui_file_state ui_file_check(const char *path,
                                 struct ui_file_print *print)
{
    int file = open_file(path);
    bool is_read;

    *print = UI_FILE_EMPTY;
    if (file < 0)
        return file == MISSING ? UI_FILE_MISSING : UI_FILE_FAILS;
    is_read = add_up(file, UINT32_MAX, print);
    rb->close(file);
    return is_read ? UI_FILE_READ : UI_FILE_FAILS;
}

bool ui_file_holds(const char *path, struct ui_file_print wanted)
{
    struct ui_file_print found;

    return ui_file_check(path, &found) == UI_FILE_READ &&
           ui_file_is_same(found, wanted);
}

/* Or MISSING, or FAILS */
static int32_t file_size(const char *path)
{
    int file = open_file(path);
    int32_t size;

    if (file < 0)
        return file;
    size = rb->ffilesize(file);
    rb->close(file);
    return size;
}

/* ---- the copy ---- */

enum copy_state { COPY_NONE, COPY_UNSEALED, COPY_SEALED,
                  COPY_FAILS,           /* it is there, but can't be read */
                  COPY_UNKNOWN };       /* is it there? */

static bool set_target(const char *path)
{
    target = path;
    return rb->strlen(path) + sizeof(UI_FILE_UNFINISHED) <= MAX_PATH;
}

/* Until the next piece of a file is read */
static const char *copy_path(void)
{
    rb->snprintf(part, MAX_PATH, "%s" UI_FILE_UNFINISHED, target);
    return part;
}

static enum copy_state read_seal(int file, struct seal *seal)
{
    off_t size = rb->ffilesize(file) - (off_t)sizeof(*seal);
    struct ui_file_print found;

    if (size < 0)
        return COPY_UNSEALED;
    if (rb->lseek(file, size, SEEK_SET) != size ||
        rb->read(file, seal, sizeof(*seal)) != (ssize_t)sizeof(*seal) ||
        rb->lseek(file, 0, SEEK_SET) != 0 || !add_up(file, size, &found))
        return COPY_FAILS;
    return !rb->memcmp(seal->magic, seal_magic, sizeof(seal_magic)) &&
           ui_file_is_same(found, seal->content) ? COPY_SEALED
                                                 : COPY_UNSEALED;
}

static enum copy_state look_at_copy(struct seal *seal)
{
    int file = open_file(copy_path());
    enum copy_state state;

    if (file < 0)
        return file == MISSING ? COPY_NONE
             : rb->file_exists(copy_path()) ? COPY_FAILS : COPY_UNKNOWN;
    state = read_seal(file, seal);
    rb->close(file);
    return state;
}

/* Where the core can't read the FAT it reads something else and says nothing.
 * A copy without a seal is thrown away, so look twice. */
static enum copy_state check_copy(struct seal *seal)
{
    enum copy_state state = look_at_copy(seal);

    if (state == COPY_UNKNOWN)
        state = look_at_copy(seal);
    return state == COPY_UNSEALED ? look_at_copy(seal) : state;
}

/* ---- from the copy to the file ---- */

/* The bytes from `start` to `end` */
static bool copy_bytes(int from, int to, uint32_t start, uint32_t end)
{
    if (rb->lseek(from, start, SEEK_SET) != (off_t)start ||
        rb->lseek(to, start, SEEK_SET) != (off_t)start)
        return false;
    while (start < end) {
        int size = MIN(end - start, PART_SIZE);

        if (rb->read(from, part, size) != size ||
            rb->write(to, part, size) != size)
            return false;
        start += size;
    }
    return true;
}

/* Those bytes, and the file ends after them.
 *
 * Closing a file that has grown may put its size in the folder before the
 * space is marked as used, and after a cut in between two files would share
 * it. Closing another file that is open for writing marks it first: here the
 * copy, in close_copy() the file. */
static bool write_bytes(uint32_t start, uint32_t end)
{
    int from = rb->open(copy_path(), O_RDWR);
    int to = from < 0 ? -1 : rb->open(target, O_RDWR | O_CREAT, 0666);
    bool is_done = to >= 0 && copy_bytes(from, to, start, end);

    if (to >= 0)
        rb->ftruncate(to, rb->ffilesize(to));   /* writes its last sector */
    if (from >= 0)
        rb->close(from);
    if (to < 0)
        return false;
    /* its result says nothing: it is an error too if a cut came after the
     * space was freed. What counts is what is read back. */
    if (rb->ffilesize(to) > (off_t)end)
        rb->ftruncate(to, end);
    return rb->close(to) == 0 && is_done;
}

/* The file as it was, if only bytes at its end were added */
static bool cut_back(int32_t old_size)
{
    if (old_size <= 0) {
        /* emptying it would free its space before the folder knows */
        if (rb->remove(target) < 0)
            return false;               /* "not there" may be a failure */
        if (old_size == MISSING)
            return true;
    }
    write_bytes(old_size, old_size);
    return file_size(target) == old_size;
}

/* A larger file gets its end first, as only that can fail for a full card:
 * until all of it is there the rest is as it was. */
static enum ui_file_result put_in_place(const struct seal *seal)
{
    int32_t new_size = seal->content.size, size, start;

    /* emptying it would free its space before the folder knows */
    if (new_size == 0)
        rb->remove(target);
    size = file_size(target);
    if (size == FAILS)
        return UI_FILE_HALF_SAVED;
    start = MAX(size, 0);
    /* write() can't say that there is no room for the last sector */
    if (size < new_size && (!write_bytes(start, new_size) ||
                            file_size(target) != new_size))
        return start >= seal->old_size && cut_back(seal->old_size)
               ? UI_FILE_NOT_SAVED : UI_FILE_HALF_SAVED;
    return write_bytes(0, new_size) &&
           ui_file_holds(target, seal->content) ? UI_FILE_SAVED
                                                : UI_FILE_HALF_SAVED;
}

/* A copy that stays after all would be put in place later */
static enum ui_file_result use_copy(const struct seal *seal)
{
    enum ui_file_result result = put_in_place(seal);
    bool is_gone = result != UI_FILE_HALF_SAVED &&
                   rb->remove(copy_path()) >= 0;

    return result == UI_FILE_NOT_SAVED && !is_gone ? UI_FILE_HALF_SAVED
                                                   : result;
}

/* The file goes with it if it is the empty one of make_target(), and goes
 * first: without the copy nothing would tell. */
static bool forget_copy(bool is_made_here)
{
    if (is_made_here && rb->remove(target) < 0)
        return false;
    return rb->remove(copy_path()) >= 0;
}

/* The file wasn't touched yet */
static bool forget_unsealed(void)
{
    int32_t size = file_size(target);

    return size != FAILS && forget_copy(size == 0);
}

/* While the copy is put in place the file's size is between the old and the
 * new one. If it isn't, somebody has changed it since: theirs stays. */
static bool was_changed_since(const struct seal *seal)
{
    int32_t size = file_size(target), old_size = MAX(seal->old_size, 0);
    int32_t new_size = seal->content.size;

    return size >= 0 && (size < MIN(old_size, new_size) ||
                         size > MAX(old_size, new_size));
}

static bool complete(const struct seal *seal)
{
    return was_changed_since(seal) ? forget_copy(false)
                                   : use_copy(seal) != UI_FILE_HALF_SAVED;
}

enum ui_file_recovery ui_file_try_recover(const char *path)
{
    struct seal seal;

    if (!set_target(path))
        return UI_FILE_WHOLE;           /* it was never saved here */
    switch (check_copy(&seal)) {
    case COPY_NONE:
        return UI_FILE_WHOLE;
    case COPY_UNSEALED:
        return forget_unsealed() ? UI_FILE_WHOLE : UI_FILE_UNSURE;
    case COPY_SEALED:
        return complete(&seal) ? UI_FILE_WHOLE : UI_FILE_INCOMPLETE;
    case COPY_FAILS:
        return UI_FILE_INCOMPLETE;
    default:
        return UI_FILE_UNSURE;
    }
}

bool ui_file_recover(const char *path)
{
    return ui_file_try_recover(path) == UI_FILE_WHOLE;
}

bool ui_file_is_half_saved(const char *path)
{
    struct seal seal;
    enum copy_state state;

    if (!set_target(path))
        return false;
    state = check_copy(&seal);
    return state != COPY_NONE && state != COPY_UNSEALED;
}

/* ---- saving ---- */

/* close_copy() needs a file, so a new one is there from the start, empty */
static bool make_target(void)
{
    int32_t size = file_size(target);
    int file;

    has_made_target = false;
    if (size != MISSING)
        return size != FAILS;
    file = rb->open(target, O_WRONLY | O_CREAT, 0666);
    if (file < 0)
        return false;
    has_made_target = true;
    return rb->close(file) == 0;
}

/* A copy that was left. false: it is needed, as the file may be incomplete,
 * or it can't be removed.
 *
 * A cut while the copy is removed can leave it under its short name. That one
 * stays: its space may be another file's by now, which removing it would
 * free. */
static bool forget_old_copy(void)
{
    struct seal seal;

    switch (check_copy(&seal)) {
    case COPY_NONE:
        return true;
    case COPY_UNSEALED:
        return forget_unsealed();
    case COPY_SEALED:                   /* or was only its removal missing? */
        return ui_file_holds(target, seal.content) && forget_copy(false);
    default:
        return false;
    }
}

bool ui_file_begin(const char *path)
{
    is_written = false;
    if (!set_target(path) || !forget_old_copy())
        return false;
    written = UI_FILE_EMPTY;
    new_file = rb->open(copy_path(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (new_file < 0)
        return false;
    is_written = make_target();
    if (!is_written)
        ui_file_finish(false);
    return is_written;
}

bool ui_file_write(const void *data, size_t size)
{
    is_written = is_written && (size == 0 ||
                 rb->write(new_file, data, size) == (ssize_t)size);
    ui_file_add(&written, data, size);
    return is_written;
}

static bool write_seal(int old_file)
{
    struct seal seal = {
        .content = written,
        .old_size = has_made_target ? MISSING : rb->ffilesize(old_file),
    };

    memcpy(seal.magic, seal_magic, sizeof(seal_magic));
    return rb->write(new_file, &seal, sizeof(seal)) == sizeof(seal);
}

/* With its seal if all is in it. The old file is closed first, also for a
 * copy that is given up: see write_bytes(). */
static bool close_copy(bool is_complete, bool *is_sealed)
{
    int old_file = rb->open(target, O_WRONLY);

    *is_sealed = is_complete && old_file >= 0 && write_seal(old_file);

    rb->ftruncate(new_file, rb->ffilesize(new_file));
    if (old_file >= 0)
        rb->close(old_file);
    return rb->close(new_file) == 0;
}

enum ui_file_result ui_file_finish(bool is_complete)
{
    enum ui_file_result result;
    struct seal seal;
    bool is_sealed, is_closed = close_copy(is_complete && is_written,
                                           &is_sealed);
    enum copy_state state = is_sealed ? check_copy(&seal) : COPY_UNSEALED;

    if (is_closed && state == COPY_SEALED &&
        ui_file_is_same(seal.content, written)) {
        result = use_copy(&seal);
        /* the old one is gone by then: once more */
        return result == UI_FILE_HALF_SAVED ? use_copy(&seal) : result;
    }
    /* without a seal a copy that stays is only in the way */
    return forget_copy(has_made_target) || state == COPY_UNSEALED
           ? UI_FILE_NOT_SAVED : UI_FILE_HALF_SAVED;
}

enum ui_file_result ui_file_save(const char *path, const void *data,
                                 size_t size)
{
    struct ui_file_print wanted = UI_FILE_EMPTY;

    ui_file_add(&wanted, data, size);
    if (!ui_file_recover(path))
        return UI_FILE_NOT_SAVED;
    if (ui_file_holds(path, wanted))
        return UI_FILE_SAVED;
    if (!ui_file_begin(path))
        return UI_FILE_NOT_SAVED;
    ui_file_write(data, size);
    return ui_file_finish(true);
}
