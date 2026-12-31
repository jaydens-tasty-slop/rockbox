/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "hash_list.h"
#include "paths.h"

/* ---- reading a line ---- */

static bool is_hash_digit(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}

static void trim_end(char *text)
{
    int length = rb->strlen(text);

    while (length > 0 && (unsigned char)text[length - 1] < ' ')
        length--;
    text[length] = '\0';
}

bool hash_line_parse(char *line, struct hash_line *parsed)
{
    int digits = 0;

    if (rb->strncmp(line, "\xEF\xBB\xBF", 3) == 0)
        line += 3;                      /* a mark that says UTF-8 */
    while (is_hash_digit(line[digits]))
        digits++;
    if (digits != MD5_STRING_LENGTH || (unsigned char)line[digits] > ' ')
        return false;
    rb->strlcpy(parsed->hash, line, sizeof(parsed->hash));

    char *name = line + digits;
    trim_end(name);
    while (*name == ' ')
        name++;
    if (*name == '*')                   /* read as binary, which all are */
        name++;
    parsed->name = name;
    return true;
}

static bool same_hash(const char *a, const char *b)
{
    return rb->strcasecmp(a, b) == 0;
}

/* The next line that has a checksum. false: the end. `skipped` counts
 * others, and may be NULL. */
static bool next_hash_line(int file, struct hash_line *parsed, int *skipped)
{
    static char line[HASH_LINE_SIZE];

    while (rb->read_line(file, line, sizeof(line)) > 0) {
        if (hash_line_parse(line, parsed))
            return true;
        if (skipped && line[0] && line[0] != '#' && line[0] != ';')
            (*skipped)++;
        rb->yield();
    }
    return false;
}

/* ---- what a file should have ---- */

/* `only_file`: a list for this file alone, which may leave out its name */
static enum hash_known compare_with(const char *list, const char *path,
                                    const char *hash, bool only_file)
{
    static char folder[MAX_PATH], named[MAX_PATH];
    enum hash_known known = HASH_UNKNOWN;
    struct hash_line parsed;
    int file = rb->open(list, O_RDONLY);

    if (file < 0)
        return HASH_UNKNOWN;
    path_folder(folder, list);
    while (known == HASH_UNKNOWN && next_hash_line(file, &parsed, NULL)) {
        bool is_it = *parsed.name ? path_resolve(named, folder, parsed.name) &&
                                    rb->strcasecmp(named, path) == 0
                                  : only_file;
        if (is_it)
            known = same_hash(parsed.hash, hash) ? HASH_SAME : HASH_DIFFERENT;
    }
    rb->close(file);
    return known;
}

/* In the list of its folder, or of one above it: a list has all that is
 * below its folder */
static enum hash_known compare_with_folders(const char *path,
                                            const char *hash, char *list)
{
    static char above[MAX_PATH];
    enum hash_known known = HASH_UNKNOWN;

    path_folder(above, path);
    while (known == HASH_UNKNOWN && above[1]) {
        if (rb->snprintf(list, MAX_PATH, "%s.md5sum", above) < MAX_PATH)
            known = compare_with(list, path, hash, false);
        path_folder(above, above);
    }
    return known;
}

enum hash_known hash_compare(const char *path, const char *hash, char *list)
{
    static const char *const endings[] = { ".md5", ".md5sum" };
    enum hash_known known;

    for (unsigned i = 0; i < ARRAYLEN(endings); i++) {
        rb->snprintf(list, MAX_PATH, "%s%s", path, endings[i]);
        known = compare_with(list, path, hash, true);
        if (known != HASH_UNKNOWN)
            return known;
    }
    return compare_with_folders(path, hash, list);
}

/* ---- checking a whole list ---- */

static struct list_check *check;
static int check_file = -1;
static int line_position;               /* of the file being read */
static struct hash_line expected;
static bool hashing;

bool list_check_start(struct list_check *the_check, const char *list)
{
    list_check_stop();
    rb->memset(the_check, 0, sizeof(*the_check));
    check_file = rb->open(list, O_RDONLY);
    if (check_file < 0)
        return false;
    rb->strlcpy(the_check->list, list, sizeof(the_check->list));
    the_check->size = rb->ffilesize(check_file);
    check = the_check;
    hashing = false;
    return true;
}

void list_check_stop(void)
{
    if (!check)
        return;
    hash_stop();
    rb->close(check_file);
    check = NULL;
}

static void add_problem(enum problem_kind kind)
{
    if (check->bad < MAX_PROBLEMS) {
        check->problems[check->bad].position = line_position;
        check->problems[check->bad].kind = kind;
    }
    check->bad++;
}

/* The folder of the list, for the names in it */
static bool resolve_in_list(char *path, const char *list, const char *name)
{
    char folder[MAX_PATH];

    path_folder(folder, list);
    return *name && path_resolve(path, folder, name);
}

static bool start_next_file(void)
{
    line_position = rb->lseek(check_file, 0, SEEK_CUR);
    check->position = line_position;
    if (!next_hash_line(check_file, &expected, &check->other_lines))
        return false;
    if (!resolve_in_list(check->path, check->list, expected.name))
        check->other_lines++;
    else if (hash_start(check->path))
        hashing = true;
    else
        add_problem(PROBLEM_MISSING);
    return true;
}

static void finish_file(enum hash_state state)
{
    hashing = false;
    if (state == HASH_FAILED)
        add_problem(PROBLEM_UNREADABLE);
    else if (same_hash(hash_text(), expected.hash))
        check->good++;
    else
        add_problem(PROBLEM_DIFFERENT);
}

bool list_check_step(void)
{
    if (!check)
        return false;
    if (hashing) {
        enum hash_state state = hash_step();

        if (state != HASH_RUNNING)
            finish_file(state);
        return true;
    }
    if (start_next_file())
        return true;
    check->position = check->size;
    check->complete = true;
    list_check_stop();
    return false;
}

bool list_check_problem(const struct list_check *the_check, int index,
                        char *path)
{
    struct hash_line parsed;
    int file = rb->open(the_check->list, O_RDONLY);
    bool found;

    if (file < 0)
        return false;
    /* lines that are no checksums may come before it, as they did then */
    rb->lseek(file, the_check->problems[index].position, SEEK_SET);
    found = next_hash_line(file, &parsed, NULL) &&
            resolve_in_list(path, the_check->list, parsed.name);
    rb->close(file);
    return found;
}

/* ---- writing a list for a folder ---- */

static struct list_writer *writer;
static int list_file = -1;
static char list_folder[MAX_PATH];      /* the one the list is in */

enum list_start list_writer_start(struct list_writer *the_writer,
                                  const char *folder)
{
    rb->memset(the_writer, 0, sizeof(*the_writer));
    if (rb->snprintf(the_writer->list, MAX_PATH, "%s.md5sum",
                     folder[1] ? folder : "/everything") >= MAX_PATH)
        return LIST_FAILED;
    if (rb->file_exists(the_writer->list))
        return LIST_EXISTS;
    if (!walk_start(&shared_walk, folder))
        return LIST_FAILED;
    list_file = rb->open(the_writer->list, O_WRONLY | O_CREAT | O_TRUNC,
                         0666);
    if (list_file < 0) {
        walk_stop(&shared_walk);
        return LIST_FAILED;
    }
    path_folder(list_folder, the_writer->list);
    writer = the_writer;
    hashing = false;
    return LIST_STARTED;
}

void list_writer_stop(bool complete)
{
    if (!writer)
        return;
    hash_stop();
    walk_stop(&shared_walk);
    rb->close(list_file);
    if (!complete || writer->write_failed)
        rb->remove(writer->list);
    writer = NULL;
}

/* The path stays readable: the walk goes on only when the file is done */
static void write_line(void)
{
    const char *name = path_below(shared_walk.path, list_folder);
    int length = MD5_STRING_LENGTH + 2 + rb->strlen(name) + 1;

    if (rb->fdprintf(list_file, "%s  %s\n", hash_text(), name) != length)
        writer->write_failed = true;
    writer->files++;
}

static void hash_file_step(void)
{
    enum hash_state state = hash_step();

    if (state == HASH_RUNNING)
        return;
    hashing = false;
    writer->bytes += hash_bytes_done();
    if (state == HASH_DONE)
        write_line();
    else
        writer->failed++;
}

/* The list itself is in the folder when that is the whole card */
static void look_at(enum walk_found found)
{
    if (found != WALK_FILE ||
        rb->strcmp(shared_walk.path, writer->list) == 0)
        return;
    if (shared_walk.path_fits && hash_start(shared_walk.path))
        hashing = true;
    else
        writer->failed++;
}

bool list_writer_step(void)
{
    if (!writer || writer->write_failed)
        return false;
    if (hashing) {
        hash_file_step();
        return true;
    }
    enum walk_found found = walk_next(&shared_walk);
    if (found == WALK_DONE) {
        writer->failed += shared_walk.unreadable;
        return false;
    }
    look_at(found);
    return true;
}
