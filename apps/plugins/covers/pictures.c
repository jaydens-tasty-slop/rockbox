/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pictures.h"
#include "font_letters.h"
#include "generated_cover.h"
#include "lib/ui/ui.h"
#include "maker.h"
#include "pages.h"
#include "mark_label.h"
#include "picture_file.h"

#define TITLE_SIZE 32          /* as much as fits under a small picture */
#ifdef HAVE_LCD_PALETTE
#define HAS_STRIPS true         /* screens are drawn in strips */
#else
#define HAS_STRIPS false
#endif
#define LABEL      (-2)         /* a slot's number: it is a letter's */

struct slot {
    struct block *blocks;
    int side;
    int number;                 /* the album's, or -1 */
    bool is_wanted;
#if UI_TOUCH
    char title[TITLE_SIZE];
    bool is_fitted;
#endif
};

static struct slot slots[PICTURE_UNITS];
static int slot_count;
static char *pool;

static struct picture_wish wanted[PICTURE_UNITS];
static int wanted_count;
static unsigned changes_seen;

static void add_slot(int first_unit, int side)
{
    struct slot *slot = &slots[slot_count++];

    slot->blocks = (struct block *)(pool + first_unit * SMALL_BYTES);
    slot->side = side;
    slot->number = -1;
}

void pictures_arrange(int large_count)
{
    /* the front picture stays where a large one comes first in both */
    int kept = slot_count > 0 && large_count > 0 &&
               slots[0].side == LARGE_SIDE ? slots[0].number : -1;

    slot_count = 0;
    for (int i = 0; i < large_count; i++)
        add_slot(4 * i, LARGE_SIDE);
    for (int unit = 4 * large_count; unit < PICTURE_UNITS; unit++)
        add_slot(unit, SMALL_SIDE);
    slots[0].number = kept;
    wanted_count = 0;
}

void pictures_init(void *memory)
{
    pool = memory;
    slot_count = 0;
    changes_seen = maker_changes();
}

void *pictures_lend(size_t *size)
{
    slot_count = MIN(slot_count, 1);
    *size = (PICTURE_UNITS - 4) * SMALL_BYTES;
    return pool + 4 * SMALL_BYTES;
}

/* ---- what is wanted ---- */

static struct slot *find_slot(int number, int side)
{
    for (int i = 0; i < slot_count; i++)
        if (slots[i].number == number && slots[i].side == side)
            return &slots[i];
    return NULL;
}

/* Tell the picture maker, each album once */
static void pass_on_wishes(void)
{
    int numbers[MAX_WISHES], count = 0;

    for (int i = 0; i < wanted_count && count < MAX_WISHES; i++)
        if (i == 0 || wanted[i].number != wanted[i - 1].number)
            numbers[count++] = wanted[i].number;
    maker_wish(numbers, count);
}

void pictures_want(const struct picture_wish *wishes, int count)
{
    count = MIN(count, PICTURE_UNITS);
    if (count == wanted_count &&
        rb->memcmp(wishes, wanted, count * sizeof(wishes[0])) == 0)
        return;
    rb->memcpy(wanted, wishes, count * sizeof(wishes[0]));
    wanted_count = count;
    for (int i = 0; i < slot_count; i++)
        slots[i].is_wanted = false;
    for (int i = 0; i < count; i++) {
        struct slot *slot = find_slot(wishes[i].number, wishes[i].side);
        if (slot)
            slot->is_wanted = true;
    }
    pass_on_wishes();
}

/* ---- loading ---- */

static struct slot *free_slot(int side)
{
    for (int i = 0; i < slot_count; i++)
        if (slots[i].side == side &&
            (slots[i].number == -1 || !slots[i].is_wanted))
            return &slots[i];
    return NULL;
}

static bool can_show(const char *letters)
{
    const unsigned char *next = (const unsigned char *)letters;
    ucschar_t letter;

    while (*next) {
        next = rb->utf8decode(next, &letter);
        if (!font_has(letter))
            return false;
    }
    return true;
}

static void generate(struct slot *slot, const struct album *album)
{
    char initials[12];

    name_initials(shown_title(album->title), initials, sizeof(initials));
    if (!can_show(initials))
        initials[0] = '\0';
    generate_cover(slot->blocks, slot->side, initials, album->key.check);
}

static void load(struct slot *slot, int number)
{
    static struct album album;

    slot->number = number;
    slot->is_wanted = true;
    album_read(number, &album);
#if UI_TOUCH
    rb->strlcpy(slot->title, shown_title(album.title), sizeof(slot->title));
    slot->is_fitted = false;
#endif
    if (!picture_file_read(album.key, slot->side, slot->blocks))
        generate(slot, &album);
}

/* An album has got its picture: what is in memory is out of date */
static void notice_changes(void)
{
    unsigned changes = maker_changes();

    if (changes == changes_seen)
        return;
    bool only_one = changes == changes_seen + 1;
    changes_seen = changes;
    for (int i = 0; i < slot_count; i++) {
        struct slot *slot = &slots[i];
        if (slot->number >= 0 && (!only_one || slot->number == maker_last()))
            load(slot, slot->number);
    }
}

bool pictures_load(void)
{
    if (maker_changes() != changes_seen) {
        notice_changes();
        return true;
    }
    for (int i = 0; i < wanted_count; i++) {
        if (find_slot(wanted[i].number, wanted[i].side))
            continue;
        struct slot *slot = free_slot(wanted[i].side);
        if (slot) {
            load(slot, wanted[i].number);
            return true;
        }
    }
    return false;
}

/* ---- for drawing ---- */

struct picture_view picture_of(int number, int side)
{
    int best_side = side > SMALL_SIDE ? LARGE_SIDE : SMALL_SIDE;
    const struct slot *slot = find_slot(number, best_side);

    if (!slot)
        slot = find_slot(number, LARGE_SIDE + SMALL_SIDE - best_side);
    if (!slot)
        return (struct picture_view){ NULL, 0 };
    return (struct picture_view){ slot->blocks, slot->side };
}

#if UI_TOUCH
/* With few colours a name is drawn once for each strip that it is in, and
 * ui_text() would shorten it each time: that took most of the time */
static void fit_title(struct slot *slot, int width)
{
    int length = rb->strlen(slot->title);

    slot->is_fitted = true;
    if (!HAS_STRIPS || ui_text_least_width(slot->title) <= width)
        return;
    do {
        do
            length--;
        while (length > 0 && ui_utf8_is_inside(slot->title + length));
        rb->strlcpy(slot->title + length, "...", sizeof(slot->title) - length);
    } while (length > 0 && (length + 3 >= TITLE_SIZE ||
                            ui_text_least_width(slot->title) > width));
}
#endif

const char *picture_title(int number, int width)
{
#if UI_TOUCH
    for (int i = 0; i < slot_count; i++) {
        if (slots[i].number == number) {
            if (!slots[i].is_fitted)
                fit_title(&slots[i], width);
            return slots[i].title;
        }
    }
#endif
    (void)number;
    (void)width;
    return "";
}

void picture_label_make(const char *label)
{
    static char shown[MARK_LABEL_SIZE];
    struct slot *slot = find_slot(LABEL, SMALL_SIDE);

    if (slot && rb->strcmp(shown, label) == 0)
        return;
    if (!slot)
        slot = free_slot(SMALL_SIDE);
    if (!slot)
        return;
    slot->number = LABEL;
    rb->strlcpy(shown, label, sizeof(shown));
    generate_cover(slot->blocks, SMALL_SIDE, mark_text(label),
                   rb->crc_32(label, rb->strlen(label), 0));
}

struct picture_view picture_of_label(void)
{
    return picture_of(LABEL, SMALL_SIDE);
}
