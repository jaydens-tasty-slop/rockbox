/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <sys/mman.h>
#include <strings.h>
#include <unistd.h>
#include "card.h"
#include "disk_cache.h"
#include "fat.h"
#include "file.h"
#include "fileobj_mgr.h"
#include "rb_namespace.h"
#include "rbunicode.h"
#include "timefuncs.h"

#define SECTORS (40 << 11)
#define RESERVED 32
#define FAT_SECTORS 640
#define FIRST_DATA (RESERVED + 2 * FAT_SECTORS)
_Static_assert(FIRST_DATA == CARD_FIRST_DATA, "card.h");
#define CLUSTERS (SECTORS - FIRST_DATA)
#define ROOT 2
#define CHAIN_END 0x0ffffff8
#define ENTRY_SIZE 32

static unsigned char *card;
long card_writes, card_reads, card_cut_at = -1;
struct calls card_failing_writes, card_failing_reads;
long card_bad_sector = -1;

/* ---- the storage driver ---- */

static bool fails(long call, struct calls failing)
{
    return call >= failing.from && call < failing.to;
}

static bool is_bad(sector_t start, int count)
{
    return card_bad_sector >= (long)start &&
           card_bad_sector < (long)start + count;
}

int storage_read_sectors(sector_t start, int count, void *data)
{
    if (fails(card_reads++, card_failing_reads) || start + count > SECTORS ||
        is_bad(start, count))
        return -1;
    memcpy(data, card + start * SECTOR, count * SECTOR);
    return 0;
}

int storage_write_sectors(sector_t start, int count, const void *data)
{
    for (int i = 0; i < count; i++) {
        if (card_writes == card_cut_at)
            _exit(CARD_CUT);
        if (fails(card_writes++, card_failing_writes) ||
            start + i >= SECTORS || is_bad(start + i, 1))
            return -1;
        memcpy(card + (start + i) * SECTOR, (const char *)data + i * SECTOR,
               SECTOR);
    }
    return 0;
}

/* ---- the rest of the core that the FAT code calls: names are ASCII ---- */

const unsigned char *utf8decode(const unsigned char *utf8, ucschar_t *code)
{
    *code = *utf8;
    return utf8 + 1;
}

unsigned char *utf8encode(unsigned long code, unsigned char *utf8)
{
    *utf8 = code;
    return utf8 + 1;
}

unsigned long utf8length(const unsigned char *utf8)
{
    return strlen((const char *)utf8);
}

unsigned long utf16len_utf8(const unsigned char *utf8)
{
    return strlen((const char *)utf8);
}

unsigned char *iso_decode_ex(const unsigned char *iso, unsigned char *utf8,
                             int code_page, int count, int size)
{
    (void)code_page;
    while (count-- > 0 && size-- > 1)
        *utf8++ = *iso++;
    return utf8;
}

time_t dostime_mktime(uint16_t date, uint16_t time)
{
    (void)date, (void)time;
    return 0;
}

void dostime_localtime(time_t time, uint16_t *date, uint16_t *dos_time)
{
    (void)time;
    *date = 0x5a21;
    *dos_time = 0;
}

struct tm *get_time(void)
{
    static struct tm now = { .tm_year = 126, .tm_mday = 1 };

    return &now;
}

/* ---- the card ---- */

static void put_number(unsigned char *place, uint32_t number, int bytes)
{
    while (bytes--) {
        *place++ = number;
        number >>= 8;
    }
}

static uint32_t number_at(const unsigned char *place, int bytes)
{
    uint32_t number = 0;

    while (bytes--)
        number = number << 8 | place[bytes];
    return number;
}

static void use_cluster(uint32_t cluster, uint32_t next)
{
    for (int fat = 0; fat < 2; fat++)
        put_number(card + (RESERVED + fat * FAT_SECTORS) * SECTOR +
                   cluster * 4, next, 4);
}

static uint32_t cluster_after(const unsigned char *image, uint32_t cluster)
{
    return number_at(image + RESERVED * SECTOR + cluster * 4, 4) & 0x0fffffff;
}

static bool is_cluster(uint32_t cluster)
{
    return cluster >= ROOT && cluster < CLUSTERS + ROOT;
}

void card_make(void)
{
    static const struct { short at, bytes; uint32_t number; } fields[] = {
        { 11, 2, SECTOR }, { 13, 1, 1 }, { 14, 2, RESERVED }, { 16, 1, 2 },
        { 21, 1, 0xf8 }, { 32, 4, SECTORS }, { 36, 4, FAT_SECTORS },
        { 44, 4, ROOT }, { 48, 2, 1 }, { 510, 2, 0xaa55 },
        /* the second sector: how much is free */
        { 512, 4, 0x41615252 }, { 512 + 484, 4, 0x61417272 },
        { 512 + 488, 4, CLUSTERS - 1 }, { 512 + 492, 4, ROOT + 1 },
        { 512 + 508, 4, 0xaa550000 },
    };

    card = mmap(NULL, SECTORS * SECTOR, PROT_READ | PROT_WRITE,
                MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (card == MAP_FAILED)
        abort();
    for (unsigned i = 0; i < ARRAYLEN(fields); i++)
        put_number(card + fields[i].at, fields[i].number, fields[i].bytes);
    use_cluster(0, CHAIN_END);
    use_cluster(1, CHAIN_END);
    use_cluster(ROOT, CHAIN_END);
}

void card_copy(unsigned char image[CARD_IMAGE])
{
    memcpy(image, card, CARD_IMAGE);
}

void card_put_back(const unsigned char image[CARD_IMAGE])
{
    memcpy(card, image, CARD_IMAGE);
}

bool card_mount(void)
{
    filesystem_init();
    if (fat_mount(IF_MV(0,) IF_MD(0,) 0) != 0)
        return false;
    root_mount_path("/", 0);
    root_mount_path("/", NSITEM_CONTENTS);
    return true;
}

void card_fill(int clusters_left)
{
    for (uint32_t i = ROOT; i < CLUSTERS + ROOT; i++)
        if (cluster_after(card, i) == 0 && clusters_left-- <= 0)
            use_cluster(i, CHAIN_END);
}

static uint32_t last_folder_cluster(void)
{
    uint32_t last = ROOT;

    while (is_cluster(cluster_after(card, last)))
        last = cluster_after(card, last);
    return last;
}

long card_last_folder_sector(void)
{
    return FIRST_DATA + last_folder_cluster() - ROOT;
}

void card_loop_folder(void)
{
    use_cluster(cluster_after(card, ROOT), ROOT);
}

/* ---- is all well on it? ---- */

static unsigned char is_used[CLUSTERS + ROOT];

struct entry {
    bool is_folder;
    uint32_t cluster, size;
};

static const unsigned char *entry_at(const unsigned char *image,
                                     uint32_t cluster, int i)
{
    return image + (FIRST_DATA + cluster - ROOT) * SECTOR + i * ENTRY_SIZE;
}

/* The entry at that place of an image's folder, if it is a file or a folder */
static bool read_entry(const unsigned char *image, uint32_t cluster, int i,
                       struct entry *entry)
{
    const unsigned char *at = entry_at(image, cluster, i);

    *entry = (struct entry){ at[11] & 0x10,
        number_at(at + 26, 2) | number_at(at + 20, 2) << 16,
        number_at(at + 28, 4) };
    return at[0] && at[0] != 0xe5 && at[0] != '.' && !(at[11] & 8);
}

static const char *file_problem(const struct entry *file)
{
    uint32_t clusters = 0;

    for (uint32_t i = file->cluster; is_cluster(i);
         i = cluster_after(card, i)) {
        if (is_used[i]++)
            return "two files share a cluster";
        if (cluster_after(card, i) == 0)
            return "a file has a free cluster";
        clusters++;
    }
    return clusters * SECTOR < file->size ? "a file is cut short" : NULL;
}

/* ---- names, long ones too: they are in the entries before a file's ---- */

#define MOST_FILES 200

struct names {
    char of[MOST_FILES][MAX_PATH];
    int count;
    char next[MAX_PATH];                /* a long one so far, */
    int next_part;                      /* 0: it is complete */
    unsigned char next_sum;             /* of the short one it belongs to */
};

static unsigned char short_name_sum(const unsigned char *at)
{
    unsigned char sum = 0;

    for (int i = 0; i < 11; i++)
        sum = (sum << 7 | sum >> 1) + at[i];
    return sum;
}

static void add_long_part(struct names *names, const unsigned char *at)
{
    static const unsigned char places[13] = {
        1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30
    };
    int part = at[0] & 0x1f, start = (part - 1) * 13;

    if (at[0] & 0x40) {                 /* the last part comes first */
        memset(names->next, 0, MAX_PATH);
        names->next_part = part;
        names->next_sum = at[13];
    }
    if (part == 0 || part != names->next_part) {
        names->next[0] = '\0';          /* a cut left only some parts */
        return;
    }
    names->next_part--;
    for (int i = 0; i < 13 && start + i < MAX_PATH - 1; i++)
        names->next[start + i] = at[places[i]] == 0xff ? 0 : at[places[i]];
}

/* false: another file has the name of this entry */
static bool add_name(struct names *names, const unsigned char *at)
{
    if (at[0] == 0 || at[0] == 0xe5) {
        names->next[0] = '\0';
        return true;
    }
    if (at[11] == 0x0f) {
        add_long_part(names, at);
        return true;
    }
    /* what a cut left of another file's long name belongs to nobody */
    if (!names->next[0] || names->next_part ||
        names->next_sum != short_name_sum(at))
        memcpy(names->next, at, 11), names->next[11] = '\0';
    for (int i = 0; i < names->count; i++)
        if (!strcasecmp(names->of[i], names->next))
            return false;
    if (names->count == MOST_FILES)
        abort();
    strcpy(names->of[names->count++], names->next);
    names->next[0] = '\0';
    return true;
}

static bool is_name_twice(uint32_t folder)
{
    static struct names names;

    names.count = 0;
    names.next[0] = '\0';
    for (uint32_t i = folder; is_cluster(i); i = cluster_after(card, i))
        for (int k = 0; k < SECTOR / ENTRY_SIZE; k++)
            if (!add_name(&names, entry_at(card, i, k)))
                return true;
    return false;
}

bool card_fats_are_same(void)
{
    const unsigned char *first = card + RESERVED * SECTOR;

    return !memcmp(first, first + FAT_SECTORS * SECTOR, FAT_SECTORS * SECTOR);
}

/* ---- */

static const char *folder_problem(uint32_t folder)
{
    const char *problem = NULL;
    struct entry entry;

    if (is_name_twice(folder))
        return "two files have one name";
    for (uint32_t i = folder; is_cluster(i); i = cluster_after(card, i)) {
        if (is_used[i]++)
            return "a folder shares a cluster";
        for (int k = 0; k < SECTOR / ENTRY_SIZE && !problem; k++) {
            if (!read_entry(card, i, k, &entry))
                continue;
            problem = entry.is_folder ? folder_problem(entry.cluster)
                                      : file_problem(&entry);
        }
    }
    return problem;
}

const char *card_problem(void)
{
    memset(is_used, 0, sizeof(is_used));
    return folder_problem(ROOT);
}

static bool was_cut(const unsigned char *before, uint32_t folder)
{
    static const unsigned char cleared[SECTOR];
    uint32_t last = folder, added;
    size_t place;
    struct entry entry;

    for (uint32_t i = folder; is_cluster(i); i = cluster_after(before, i)) {
        last = i;
        for (int k = 0; k < SECTOR / ENTRY_SIZE; k++)
            if (read_entry(before, i, k, &entry) && entry.is_folder &&
                was_cut(before, entry.cluster))
                return true;
    }
    added = cluster_after(card, last);
    place = (size_t)(FIRST_DATA + added - ROOT) * SECTOR;
    return is_cluster(added) && place < CARD_IMAGE &&
           !memcmp(card + place, before + place, SECTOR) &&
           memcmp(card + place, cleared, SECTOR);
}

bool card_folder_was_cut(const unsigned char before[CARD_IMAGE])
{
    return was_cut(before, ROOT);
}

bool card_chain_was_cut(void)
{
    for (uint32_t i = ROOT; i < CLUSTERS + ROOT; i++) {
        uint32_t next = cluster_after(card, i);

        if (is_cluster(next) && cluster_after(card, next) == 0)
            return true;
    }
    return false;
}
