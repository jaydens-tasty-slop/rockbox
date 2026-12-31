/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What blackjack takes over from the one before it: the most money in
 * blackjack.score, once, while there is no blackjack.dat. */
#include <sys/stat.h>
#include "../blackjack.h"
#include "lib/ui/ui_files.h"

#define OLD_FILE "blackjack.score"
#define NEW_FILE "blackjack.dat"
#define COPY     PLUGIN_DATA_DIR "/" NEW_FILE UI_FILE_UNFINISHED
#define KEPT_COPY "copy.kept"

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            printf("line %d: %s\n", __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

/* ---- the player ---- */

static bool file_exists(const char *path)
{
    return access(path, F_OK) == 0;
}

/* Like the ones in the core, only simpler */
static int read_line(int file, char *line, int size)
{
    int length = 0, read_bytes = 0;
    char c;

    while (read(file, &c, 1) == 1) {
        read_bytes++;
        if (c == '\n')
            break;
        if (c != '\r' && length < size - 1)
            line[length++] = c;
    }
    line[length] = '\0';
    return read_bytes;
}

static bool settings_parseline(char *line, char **name, char **value)
{
    char *colon = strchr(line, ':');

    if (*line == '#' || !colon)
        return false;
    *colon = '\0';
    *name = line;
    *value = colon + 1 + strspn(colon + 1, " \t\r\n");
    return true;
}

static uint32_t crc_32(const void *data, uint32_t size, uint32_t crc)
{
    for (const uint8_t *byte = data; size > 0; byte++, size--) {
        crc ^= *byte;
        for (int bit = 0; bit < 8; bit++)
            crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320 : 0);
    }
    return crc;
}

static off_t file_size(int file)
{
    struct stat about;

    return fstat(file, &about) < 0 ? -1 : about.st_size;
}

/* A save ends with this. The copy goes on under another name. */
static int remove_file(const char *path)
{
    return strcmp(path, COPY) ? remove(path) : rename(path, KEPT_COPY);
}

static void splash(int ticks, const char *text)
{
    (void)ticks;
    printf("%s\n", text);
    exit(1);
}

static size_t copy_text(char *to, const char *from, size_t size)
{
    snprintf(to, size, "%s", from);
    return strlen(from);
}

static long tick = 1234;
static const struct test_api api = {
    .open = open, .read = read, .write = write, .close = close,
    .lseek = lseek, .ffilesize = file_size, .ftruncate = ftruncate,
    .remove = remove_file, .rename = rename, .memcmp = memcmp,
    .splash = splash,
    .file_exists = file_exists, .read_line = read_line,
    .settings_parseline = settings_parseline, .crc_32 = crc_32,
    .snprintf = snprintf, .strlcpy = copy_text, .strlen = strlen,
    .memset = memset, .memcpy = memcpy, .atoi = atoi, .current_tick = &tick,
};
const struct test_api *rb = &api;

/* ---- a visit to the game ---- */

const struct ui_screen blackjack_table_screen = { "table" };
enum plugin_status plugin_start(const void *parameter);

static uint32_t most_seen, most_reached;

enum plugin_status ui_run(const struct ui_app *app)
{
    CHECK(bj_is_valid(&blackjack.game));
    CHECK(blackjack.game.chips == CHIPS_AT_START || most_reached);
    most_seen = blackjack.record.most_chips;
    blackjack.record.most_chips = MAX(most_seen, most_reached);
    app->leave(PLUGIN_OK);
    return PLUGIN_OK;
}

/* The record at the start; `reached` chips are won then */
static uint32_t visit(uint32_t reached)
{
    most_reached = reached;
    CHECK(plugin_start(NULL) == PLUGIN_OK);
    CHECK(file_exists(NEW_FILE));
    return most_seen;
}

static void write_old(const char *text, size_t size)
{
    int file = open(OLD_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);

    CHECK(file >= 0 && write(file, text, size) == (ssize_t)size);
    close(file);
}

/* The record that a first start takes from an old file with this in it */
static uint32_t taken_from(const char *text, size_t size)
{
    remove(NEW_FILE);
    write_old(text, size);
    return visit(0);
}
#define TAKEN_FROM(text) taken_from(text, sizeof(text) - 1)

/* The last save was cut off when its copy was complete */
static void bring_back_copy(void)
{
    CHECK(rename(KEPT_COPY, COPY) == 0);
}

static void write_start(const char *path, int flags)
{
    int file = open(path, O_WRONLY | flags, 0666);

    CHECK(file >= 0 && write(file, "half", 4) == 4);
    close(file);
}

int main(void)
{
    char noise[4000];

    /* neither file */
    CHECK(visit(0) == 0);

    /* the old one alone, full and with places left; it stays */
    CHECK(TAKEN_FROM("2350:-1:\n1800:-1:\n1200:-1:\n900:-1:\n20:-1:\n") ==
          2350);
    CHECK(TAKEN_FROM("1450:-1:\n0:0:\n0:0:\n0:0:\n0:0:\n") == 1450);
    CHECK(file_exists(OLD_FILE));

    /* both: the new one counts, whichever is higher */
    CHECK(visit(5000) == 1450);
    write_old("9000:-1:\n", 9);
    CHECK(visit(0) == 5000);

    /* beside the old one: a copy alone, */
    CHECK(TAKEN_FROM("1450:-1:\n") == 1450);
    CHECK(visit(5000) == 1450);
    bring_back_copy();
    CHECK(remove(NEW_FILE) == 0);
    CHECK(visit(0) == 5000);
    /* a copy and the file half written, */
    write_old("9000:-1:\n", 9);
    CHECK(visit(6000) == 5000);
    bring_back_copy();
    write_start(NEW_FILE, 0);
    CHECK(visit(0) == 6000);
    /* and a first save cut off before its copy was complete */
    write_start(COPY, O_CREAT | O_TRUNC);
    CHECK(truncate(NEW_FILE, 0) == 0);
    CHECK(visit(0) == 9000);

    /* damaged or empty */
    CHECK(TAKEN_FROM("") == 0);
    CHECK(TAKEN_FROM("\n\n:\n::\n1800\n1800:\nabc:-1:\n-50:-1:\n") == 0);
    CHECK(TAKEN_FROM("23") == 0);
    CHECK(TAKEN_FROM("23x!\0\xff\n1700:-1:\n") == 1700);
    srand(1);
    for (int i = 0; i < 300; i++) {
        for (unsigned k = 0; k < sizeof(noise); k++)
            noise[k] = rand() >> 8;
        CHECK(taken_from(noise, sizeof(noise)) <= INT32_MAX);
    }
    return 0;
}
