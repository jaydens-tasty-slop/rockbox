/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "plugin.h"
#include "lib/ui/ui_texts.h"
#include "plugintexts/reader.h"
#include "book.h"
#include "divide.h"
#include "encoding.h"
#include "fonts.h"
#include "links.h"
#include "marks.h"
#include "paths.h"
#include "reader_storage.h"

#define PLACE_VERSION      1
#define OPTIONS_VERSION    1
#define FLAT_FORMAT        2        /* of the flat file: another one is made anew */
/* A share of a chapter is a number up to this: thousandths are too coarse to
 * find a page again in a large file. */
#define WHOLE_CHAPTER      0x10000
/* A chapter up to this size is unpacked at once, without a message. */
#define QUICK_CHAPTER      40000

/* Where the reader is; saved for each book. */
struct place
{
    uint32_t version;
    uint32_t chapter;
    uint32_t offset;                /* in the chapter's flat text */
};

/* Which chapter the flat file on the card holds. */
struct flat_owner
{
    uint32_t book;                  /* hash of its path */
    uint32_t stamp;                 /* of its file */
    uint32_t chapter;
    struct text_options options;
    uint8_t format;                 /* FLAT_FORMAT */
};

/* How a plain text file is read; saved for each. */
struct saved_options
{
    uint32_t version;
    struct text_options options;
    uint8_t unused;
};

enum arrival { ARRIVE_AT_OFFSET, ARRIVE_AT_END, ARRIVE_AT_ANCHOR, ARRIVE_AT_SHARE };

/* What to do once the chapter is unpacked. */
struct trip
{
    int chapter;
    enum arrival arrival;
    uint32_t value;                 /* offset, anchor, or part of WHOLE_CHAPTER */
    int skip;                       /* direction to go on in if it is empty */
    bool turned;                    /* has skipped to the end and come back */
};

static struct
{
    enum book_state state;
    ui_text_id problem;             /* 0: none */
    char path[MAX_PATH];
    uint32_t hash;
    uint32_t stamp;                 /* another one when the file has changed */
    bool is_epub;
    struct text_options options;    /* 0 for an epub */
    bool is_known;                  /* its facts are read; an epub is open */
    int chapter;
    struct epub_chapter facts;      /* of that chapter */
    /* The place the reader went to. The page around it starts elsewhere with
     * each font, so its start would creep back. */
    uint32_t place;
    /* The place on the card is a better one, because it couldn't be read, or
     * because this chapter's text is cut short before it. */
    bool saved_is_unreadable;
    bool is_short_of_place;
    bool is_cut;                    /* the chapter's text ends too soon */
    uint32_t next_word;
    struct trip trip;
    struct book_format format;
} book;

/* Whom to ask while a chapter is unpacked. */
static struct
{
    book_watch_function function;
    bool in_chapter;                /* else small files of the book */
    bool stopped;
} watch;

#ifdef READER_PICTURES
static struct
{
    uint32_t wanted;                /* its link's path; 0: none */
    char path[sizeof(READER_DATA_DIR "/" READER_PICTURE) + 8];
} picture;
#endif

static struct epub epub;
/* Where the last pages turned over started, so that going back shows them as
 * they were. The oldest ones are forgotten. */
#define TURNED_PAGES 32

struct turned_pages
{
    uint32_t start[TURNED_PAGES];
    unsigned count;                 /* turned since the last jump */
    unsigned oldest;
};

/* What the open page needs. While a chapter is unpacked there is no page, so
 * this is in the same memory, after the lists of the screens over the page. */
struct reading
{
    struct layout layout;
    struct layout_page page;
    struct turned_pages turned;
    struct layout_run run;          /* for book_run_memory() */
    struct font_widths widths[2];   /* for fonts_keep_widths() */
    struct recent_book moving[2];   /* for recent_add() */
    struct marks marks;             /* for marks_load() */
};

/* Not the memory that is left beside the plugin: like this a build where it
 * isn't enough doesn't link. */
static union
{
    struct epub_work epub;
    struct plain_text_work text;
    struct
    {
        uint8_t lists[sizeof(struct epub_work) - sizeof(struct reading)];
        struct reading reading;
    };
} memory;

_Static_assert(sizeof(memory.lists) >= BOOK_ROWS_SIZE, "BOOK_ROWS_SIZE");

static struct reading *const reading = &memory.reading;
static bool layout_is_open;         /* not in there: unpacking writes over it */
static bool arrives_by_link;        /* the trip is to where a link leads */

/* ---- Small facts ---------------------------------------------------------- */

enum book_state book_state(void) { return book.state; }
const char *book_problem(void) { return ui_tr(book.problem); }
const char *book_path(void) { return book.path; }
bool book_is_known(void) { return book.is_known; }
const struct layout_page *book_page(void) { return &reading->page; }
struct layout_run *book_run_memory(void) { return &reading->run; }
struct recent_book *book_moving_records(void) { return reading->moving; }

const char *book_title(void)
{
    if (book.is_epub && book.is_known && epub.header.title[0])
        return epub.header.title;
    const char *slash = rb->strrchr(book.path, '/');
    return slash ? slash + 1 : book.path;
}

static int chapter_count(void)
{
    return book.is_epub ? epub.header.chapter_count : 1;
}

bool book_has_room(void)
{
    int first = rb->open(book.path, O_RDONLY);
    int second = rb->open(book.path, O_RDONLY);

    if (first >= 0)
        rb->close(first);
    if (second >= 0)
        rb->close(second);
    return first >= 0 && second >= 0;
}

static ui_text_id card_problem(void)
{
    bool too_many = rb->file_exists(book.path) && !book_has_room();
    return too_many ? READER_TOO_MANY_FILES : READER_CARD_PROBLEM;
}

static void fail(ui_text_id problem)
{
    book.problem = problem;
    book.state = BOOK_FAILED;
}

/* ---- The place that is saved ------------------------------------------------ */

void book_data_path(char *path, size_t size, const char *kind)
{
    rb->snprintf(path, size, READER_DATA_DIR "/%08lx.%s", (unsigned long)book.hash, kind);
}

static struct place load_place(void)
{
    char path[80];
    struct place place;

    book_data_path(path, sizeof(path), "pos");
    book.saved_is_unreadable = storage_is_unreadable(path);
    if (!storage_load(path, &place, sizeof(place)) || place.version != PLACE_VERSION
        || place.chapter >= (uint32_t)chapter_count())
        return (struct place){ PLACE_VERSION, 0, 0 };
    return place;
}

static bool save_place(const struct place *place)
{
    char path[80];
    if (book.saved_is_unreadable || book.is_short_of_place)
        return true;
    book_data_path(path, sizeof(path), "pos");
    return storage_save(path, place, sizeof(*place));
}

static struct place current_place(void)
{
    struct book_place text;
    if (trail_is_in_note(&text))
        return (struct place){ PLACE_VERSION, text.chapter, text.offset };
    return (struct place){ PLACE_VERSION, book.chapter, book.place };
}

bool book_save(void)
{
    struct place place = current_place();
    return book.state != BOOK_READING || save_place(&place);
}

/* ---- Unpacking a chapter ----------------------------------------------------- */

void book_set_watch(book_watch_function function)
{
    watch.function = function;
}

bool io_breathe(void)
{
    static long last;

    if (TIME_BEFORE(*rb->current_tick, last + HZ / 50))
        return false;
    rb->yield();
    last = *rb->current_tick;
    return true;
}

bool io_go_on(uint32_t done, uint32_t total)
{
    if (io_breathe() && !watch.stopped && watch.function)
        watch.stopped = !watch.function(watch.in_chapter && total
                                        ? (int)divide((uint64_t)done * 1000, total) : -1);
    return !watch.stopped;
}

void *book_rows_memory(void)
{
    return memory.lists;
}

/* Writes the chapter's flat file. */
static enum unpack_result unpack(int chapter, uint32_t anchor, uint32_t *anchor_offset)
{
    if (!book.is_epub)
        return plain_text_unpack(book.path, book.options, READER_FLAT_FILE, &memory.text);
    return epub_unpack_chapter(&epub, chapter, anchor, READER_FLAT_FILE, &memory.epub,
                               anchor_offset);
}

static bool flat_file_is(const struct flat_owner *wanted)
{
    struct flat_owner owner;
    return storage_load(READER_OWNER_FILE, &owner, sizeof(owner))
        && !rb->memcmp(&owner, wanted, sizeof(owner));
}

static bool read_facts(int chapter)
{
    bool complete = !book.is_epub || epub_get_chapter(&epub, chapter, &book.facts);
    book_rest();
    return complete;
}

/* Unpacks the chapter if the flat file isn't it already. A cut one gets no
 * owner, so it is tried again next time. */
static bool provide_flat_file(int chapter, uint32_t anchor, uint32_t *anchor_offset)
{
    struct flat_owner owner = { book.hash, book.stamp, chapter, book.options, FLAT_FORMAT };

    book.is_cut = book.is_short_of_place = false;
    if (!anchor && flat_file_is(&owner))
        return true;
    rb->remove(READER_OWNER_FILE);
    rb->remove(READER_FLAT_FILE);   /* never show the old text as this one */
    watch.in_chapter = true;
    enum unpack_result result = unpack(chapter, anchor, anchor_offset);
    watch.in_chapter = false;
    if (result == UNPACK_COMPLETE)
        storage_write(READER_OWNER_FILE, &owner, sizeof(owner));
    book.is_cut = result == UNPACK_CUT_SHORT;
    if ((result == UNPACK_COMPLETE || book.is_cut) && !watch.stopped)
        return true;
    rb->remove(READER_FLAT_FILE);   /* it may have filled the card */
    return false;
}

static void close_layout(void)
{
    if (layout_is_open)
        layout_close(&reading->layout);
    layout_is_open = false;
    fonts_keep_widths(NULL);        /* their memory goes with the page */
    marks_forget();
}

static bool open_chapter(int chapter, uint32_t anchor, uint32_t *anchor_offset)
{
    close_layout();
    if (!read_facts(chapter) || !provide_flat_file(chapter, anchor, anchor_offset)
        || !layout_open(&reading->layout, READER_FLAT_FILE))
        return false;
    layout_is_open = true;
    book.chapter = chapter;
    return true;
}

/* ---- Moving ------------------------------------------------------------------ */

/* The place follows a page the reader turned to. */
static void note_place(void)
{
    book.place = reading->page.start;
}

static void remember_page(void)
{
    struct turned_pages *turned = &reading->turned;

    turned->start[turned->count++ % TURNED_PAGES] = reading->page.start;
    if (turned->count - turned->oldest > TURNED_PAGES)
        turned->oldest++;
}

static bool show_remembered_page(void)
{
    struct turned_pages *turned = &reading->turned;

    if (turned->count == turned->oldest)
        return false;
    layout_forward(&reading->layout, turned->start[--turned->count % TURNED_PAGES],
                   &reading->page);
    return true;
}

static void show_page_at(uint32_t offset)
{
    bool is_past_end = offset >= reading->layout.size;

    if (is_past_end)
        offset = reading->layout.size ? reading->layout.size - 1 : 0;
    book.is_short_of_place |= is_past_end && book.is_cut;
    layout_forward(&reading->layout, offset, &reading->page);
    book.place = is_past_end ? reading->page.start : offset;
}

static void apply_format(void)
{
    reading->turned.count = reading->turned.oldest = 0;
    fonts_keep_widths(reading->widths);
    reading->layout.font = fonts_for_layout();
    reading->layout.width = book.format.width;
    reading->layout.height = book.format.height;
    reading->layout.line_gap = book.format.line_gap;
    reading->layout.justify = book.format.justify;
}

static void arrive(const struct trip *trip, uint32_t anchor_offset)
{
    uint32_t offset = trip->value;

    if (trip->arrival == ARRIVE_AT_END && layout_backward(&reading->layout, reading->layout.size, &reading->page))
    {
        note_place();
        return;
    }
    if (trip->arrival == ARRIVE_AT_END)
        offset = 0;
    else if (trip->arrival == ARRIVE_AT_ANCHOR)
        offset = anchor_offset;
    else if (trip->arrival == ARRIVE_AT_SHARE)
        offset = (uint64_t)reading->layout.size * trip->value / WHOLE_CHAPTER;
    show_page_at(offset);
}

/* The next chapter to try after an empty one, such as a cover picture; past
 * the book's end or start it turns around once. -1: there is none. */
static int chapter_after_empty(struct trip *trip)
{
    int next = trip->chapter + trip->skip;
    if (next >= 0 && next < chapter_count())
        return next;
    if (trip->turned)
        return -1;
    trip->turned = true;
    trip->skip = -trip->skip;
    trip->arrival = trip->skip < 0 ? ARRIVE_AT_END : ARRIVE_AT_OFFSET;
    trip->value = 0;
    next = trip->chapter + trip->skip;
    return next < chapter_count() ? next : -1;
}

/* Is the place where a note's link back arrived on the page of the text, or up
 * to a page before? Many lead to the start of the paragraph. */
static bool is_way_back(uint32_t text, uint32_t arrived)
{
    struct layout_page *page = &reading->page;

    layout_forward(&reading->layout, MIN(text, arrived), page);
    if (arrived < text && text >= page->next)
        layout_forward(&reading->layout, page->next, page);
    return MAX(text, arrived) < page->next;
}

/* A note's own link back to the text is the same as going back. */
static void notice_return(void)
{
    uint32_t arrived = book.place;
    int link = trail_length() - 2;

    if (!arrives_by_link || link < 0)
        return;
    for (; link >= 0; link--)
    {
        struct book_place place = trail_place(link);
        if (place.chapter != (uint32_t)book.chapter || !is_way_back(place.offset, arrived))
            continue;
        trail_cut(link);
        show_page_at(place.offset);
        return;
    }
    show_page_at(arrived);
}

/* Goes to the trip's chapter. If it is empty the trip goes on to another one,
 * and the state stays BOOK_OPENING. */
static void make_one_step(void)
{
    struct trip *trip = &book.trip;
    uint32_t anchor_offset = 0;
    uint32_t anchor = trip->arrival == ARRIVE_AT_ANCHOR ? trip->value : 0;

    book.problem = 0;
    if (!open_chapter(trip->chapter, anchor, &anchor_offset))
    {
        if (watch.stopped)
            book.state = BOOK_STOPPED;
        else
            fail(book.problem ? book.problem : card_problem());
    }
    else if (reading->layout.size)
    {
        apply_format();
        arrive(trip, anchor_offset);
        notice_return();
        arrives_by_link = false;
        book.state = BOOK_READING;
        marks_load(&reading->marks);
    }
    else
    {
        trip->chapter = chapter_after_empty(trip);
        if (trip->chapter < 0)
            fail(book.is_epub ? READER_NO_TEXT_IN_BOOK : READER_NO_TEXT_IN_FILE);
    }
    book_rest();
}

#ifdef READER_PICTURES
/* The trip that is waiting leads back to the page. */
static void unpack_picture(void)
{
    close_layout();
    rb->strlcpy(picture.path, READER_DATA_DIR "/" READER_PICTURE, sizeof(picture.path));
    watch.in_chapter = true;
    bool complete = epub_unpack_picture(&epub, picture.wanted, picture.path,
                                                sizeof(picture.path), &memory.epub);
    watch.in_chapter = false;
    picture.wanted = 0;
    book_rest();
    if (complete)
        book.state = BOOK_SHOWS_PICTURE;
    else
        book_forget_picture();      /* it may have filled the card */
    watch.stopped = false;          /* that was for the picture */
}
#endif

static bool is_quick(int chapter)
{
    struct epub_chapter facts;
    return book.is_epub && epub_get_chapter(&epub, chapter, &facts)
        && facts.entry.size <= QUICK_CHAPTER && facts.entry.packed_size <= QUICK_CHAPTER;
}

static void start_trip(int chapter, enum arrival arrival, uint32_t value, int skip)
{
    struct place here = current_place();

    book.trip = (struct trip){ chapter, arrival, value, skip, false };
    book.state = BOOK_OPENING;
    if (is_quick(chapter))
    {
        watch.stopped = false;
        make_one_step();
    }
    /* The rest is for book_work(), and the reader may not wait for it. */
    if (book.state != BOOK_READING)
        save_place(&here);
}

/* A trip that isn't for looking something up. */
static void leave_for(int chapter, enum arrival arrival, uint32_t value, int skip)
{
    start_trip(chapter, arrival, value, skip);
    trail_clear();                  /* only now: the place to save was in it */
}

bool book_next_page(void)
{
    if (book.state != BOOK_READING)
        return false;
    fonts_check_widths();
    if (reading->page.next < reading->layout.size)
    {
        remember_page();
        layout_forward(&reading->layout, reading->page.next, &reading->page);
        note_place();
    }
    else if (book.chapter + 1 < chapter_count())
        start_trip(book.chapter + 1, ARRIVE_AT_OFFSET, 0, 1);
    else
        return false;
    trail_turn_page(1);
    return true;
}

bool book_previous_page(void)
{
    if (book.state != BOOK_READING)
        return false;
    if (trail_is_at_link())
        return book_return();
    trail_turn_page(-1);
    fonts_check_widths();
    if (show_remembered_page() || layout_backward(&reading->layout, reading->page.start, &reading->page))
    {
        note_place();
        return true;
    }
    if (!book.chapter)
        return false;
    start_trip(book.chapter - 1, ARRIVE_AT_END, 0, -1);
    return true;
}

void book_set_format(const struct book_format *format)
{
    book.format = *format;
    if (book.state != BOOK_READING)
        return;
    apply_format();
    show_page_at(book.place);
}

bool book_next_run(const struct layout_line *line, struct layout_cursor *cursor,
                   struct layout_run *run)
{
    return layout_next_run(&reading->layout, line, cursor, run);
}

void book_page_text(char *text, size_t size)
{
    uint32_t at = reading->page.start;
    struct word word;

    text[0] = '\0';
    while (words_next(&reading->layout, &at, &word)
           && rb->strlen(text) + 1 + rb->strlen(word.text) < size)
    {
        if (text[0])
            rb->strlcat(text, " ", size);
        rb->strlcat(text, word.text, size);
    }
}

/* ---- Places in the whole book -------------------------------------------------- */

int book_progress(void)
{
    bool on_last_page = reading->page.next >= reading->layout.size && book.place >= reading->page.start;
    uint32_t done = on_last_page ? reading->layout.size : book.place;
    int share = reading->layout.size ? divide((uint64_t)done * 1000, reading->layout.size) : 0;

    if (!book.is_epub)
        return share;
    if (!epub.header.text_size)
        return 0;
    return divide(book.facts.text_before * (uint64_t)1000
                  + (uint64_t)book.facts.entry.size * share, epub.header.text_size);
}

void book_go_to_progress(int thousandths)
{
    struct epub_chapter chapter;
    int number = 0;
    uint32_t share = divide((uint64_t)thousandths * WHOLE_CHAPTER, 1000);

    if (thousandths >= 1000)
    {
        leave_for(chapter_count() - 1, ARRIVE_AT_END, 0, -1);
        return;
    }
    if (book.is_epub)
    {
        uint32_t wanted = divide((uint64_t)epub.header.text_size * thousandths, 1000);
        for (int i = 0; epub_get_chapter(&epub, i, &chapter) && chapter.text_before <= wanted; i++)
            number = i;
        if (!epub_get_chapter(&epub, number, &chapter))
            return;
        share = chapter.entry.size
              ? divide((uint64_t)(wanted - chapter.text_before) * WHOLE_CHAPTER, chapter.entry.size) : 0;
    }
    leave_for(number, ARRIVE_AT_SHARE, share, 1);
}

struct book_place book_place(void)
{
    return (struct book_place){ book.chapter, book.place };
}

uint32_t book_text_size(void)
{
    return reading->layout.size;
}

void book_go_to_place(struct book_place place)
{
    if (book.state != BOOK_READING || place.chapter >= (uint32_t)chapter_count())
        return;
    leave_for(place.chapter, ARRIVE_AT_OFFSET, place.offset, 1);
}

/* ---- Links ----------------------------------------------------------------------- */

bool book_next_link(uint32_t *at)
{
    return book.is_epub && links_next(&reading->layout, &reading->page, at);
}

bool book_find_link(int x, int y, int reach, uint32_t *at)
{
    return book.is_epub && links_find(&reading->layout, &reading->page, x, y, reach,
                                      &reading->run, at);
}

void book_link_text(uint32_t at, char *text, int size)
{
    links_text(&reading->layout, at, text, size);
}

bool book_follow_link(uint32_t at)
{
    char text[16];
    struct flat_link link = links_target(&reading->layout, at);
    int chapter = epub_find_chapter(&epub, link.path);

    if (chapter < 0)
        return false;
    links_text(&reading->layout, at, text, sizeof(text));
    trail_follow(book_place(), links_is_note(text));
    arrives_by_link = true;
    start_trip(chapter, link.anchor ? ARRIVE_AT_ANCHOR : ARRIVE_AT_OFFSET, link.anchor, 1);
    return true;
}

#ifdef READER_PICTURES
bool book_link_is_picture(uint32_t at)
{
    return links_target(&reading->layout, at).anchor == FLAT_PICTURE;
}

void book_open_picture(uint32_t at)
{
    picture.wanted = links_target(&reading->layout, at).path;
    book.trip = (struct trip){ book.chapter, ARRIVE_AT_OFFSET, book.place, 1, false };
    book.state = BOOK_OPENING;
}

const char *book_picture(void) { return picture.path; }

void book_forget_picture(void)
{
    static const char *const endings[] = { ".png", ".jpg", ".jpeg", ".gif", ".bmp" };
    char path[sizeof(picture.path)];

    for (int i = 0; i < (int)ARRAYLEN(endings); i++)
    {
        rb->snprintf(path, sizeof(path), READER_DATA_DIR "/" READER_PICTURE "%s", endings[i]);
        if (rb->file_exists(path))
            rb->remove(path);
    }
}
#endif

bool book_can_return(void)
{
    return trail_length() > 0;
}

bool book_return(void)
{
    int last = trail_length() - 1;

    if (book.state != BOOK_READING || last < 0)
        return false;
    struct book_place place = trail_place(last);
    start_trip(place.chapter, ARRIVE_AT_OFFSET, place.offset, 1);
    trail_cut(last);                /* only now: that saved the place */
    return true;
}

bool book_is_in_note(void)
{
    struct book_place text;
    return trail_is_in_note(&text);
}

int book_contents_count(void)
{
    if (!book.is_epub)
        return 0;
    return epub.header.contents_count ? epub.header.contents_count : epub.header.chapter_count;
}

bool book_contents_line(int index, struct epub_contents *line)
{
    if (epub.header.contents_count)
        return epub_get_contents(&epub, index, line);
    rb->memset(line, 0, sizeof(*line));
    line->chapter = index;
    rb->snprintf(line->title, sizeof(line->title), ui_tr(READER_PART), index + 1);
    return true;
}

int book_contents_here(void)
{
    struct epub_contents line;
    int here = 0;

    /* Lines with an anchor are not looked up: the first of the chapter will
     * do. */
    for (int i = 0; i < book_contents_count() && book_contents_line(i, &line)
                    && line.chapter <= book.chapter; i++)
        if (!line.anchor || line.chapter < book.chapter)
            here = i;
    return here;
}

void book_go_to_contents(int index)
{
    struct epub_contents line;
    if (!book_contents_line(index, &line))
        return;
    leave_for(line.chapter, line.anchor ? ARRIVE_AT_ANCHOR : ARRIVE_AT_OFFSET, line.anchor, 1);
}

/* ---- Word by word ----------------------------------------------------------------- */

void book_start_words(void)
{
    trail_read_here();
    book.next_word = book.place;
}

bool book_next_word(struct word *word)
{
    struct word next;
    if (book.state != BOOK_READING || !words_next(&reading->layout, &book.next_word, &next))
        return false;
    *word = next;                   /* at the end the last one stays */
    book.place = word->start;
    return true;
}

void book_previous_sentence(void)
{
    book.next_word = book.place = words_sentence_before(&reading->layout, book.next_word);
}

bool book_next_chapter(void)
{
    if (book.state != BOOK_READING || book.chapter + 1 >= chapter_count())
        return false;
    leave_for(book.chapter + 1, ARRIVE_AT_OFFSET, 0, 1);
    book_start_words();
    return true;
}

/* ---- Plain text files --------------------------------------------------------------- */

bool book_is_plain_text(void)
{
    return book.state == BOOK_READING && !book.is_epub;
}

bool book_is_as_it_is(void)
{
    return !book.is_epub && plain_text_is_as_it_is(book.path, book.options);
}

struct text_options book_text_options(void)
{
    return book.options;
}

bool book_is_cut(void)
{
    return book.is_cut;
}

static struct text_options load_text_options(void)
{
    struct text_options options = { ENCODING_AUTOMATIC, LINES_AUTOMATIC, 0 };
    char path[80];
    struct saved_options saved;

    book_data_path(path, sizeof(path), "txt");
    if (storage_load(path, &saved, sizeof(saved)) && saved.version == OPTIONS_VERSION
        && saved.options.encoding < ENCODING_COUNT && saved.options.lines < LINES_COUNT)
        options = saved.options;
    options.codepage = rb->global_settings->default_codepage;
    return options;
}

void book_set_text_options(struct text_options options)
{
    char path[80];
    struct saved_options saved = { OPTIONS_VERSION, options, 0 };

    /* A share of a cut text is no place to go to. */
    if (!book_is_plain_text() || book.is_cut || !rb->memcmp(&options, &book.options, sizeof(options)))
        return;
    uint32_t size = reading->layout.size;
    uint32_t share = size ? divide((uint64_t)book.place * WHOLE_CHAPTER, size) : 0;
    book_data_path(path, sizeof(path), "txt");
    storage_save(path, &saved, sizeof(saved));
    book.options = options;
    start_trip(0, ARRIVE_AT_SHARE, share, 1);
}

/* ---- The book's file ------------------------------------------------------------- */

/* The time comes only with a listing of the folder. */
static uint32_t file_time(const char *path)
{
    char folder[MAX_PATH];
    const char *name = rb->strrchr(path, '/');
    uint32_t time = 0;

    if (!name)
        return 0;
    rb->strlcpy(folder, path, MIN((size_t)(name - path) + 2, sizeof(folder)));
    DIR *listing = rb->opendir(folder);
    struct dirent *entry;
    while (listing && !time && (entry = rb->readdir(listing)))
        if (!rb->strcasecmp((const char *)entry->d_name, name + 1))
            time = rb->dir_get_info(listing, entry).mtime;
    if (listing)
        rb->closedir(listing);
    return time;
}

/* Another number when the file has changed. False if it is gone. */
static bool read_stamp(void)
{
    int file = rb->open(book.path, O_RDONLY);
    if (file < 0)
        return false;
    book.stamp = (uint32_t)rb->ffilesize(file) * 31;
    rb->close(file);
    book.stamp += file_time(book.path);
    return true;
}

/* ---- Opening and closing --------------------------------------------------------- */

void book_open(const char *path)
{
    book_close();
    rb->strlcpy(book.path, path, sizeof(book.path));
    book.hash = text_hash(path);
    book.is_epub = path_has_ending(path, ".epub");
    book.options = book.is_epub ? (struct text_options){ 0 } : load_text_options();
    book.problem = 0;
    book.state = BOOK_OPENING;
}

static bool open_epub(void)
{
    static const ui_text_id problems[] = {
        [EPUB_NOT_A_BOOK] = READER_NOT_A_BOOK,
        [EPUB_PROTECTED] = READER_PROTECTED,
    };
    char index_path[EPUB_PATH_SIZE];

    book_data_path(index_path, sizeof(index_path), "idx");
    enum epub_result result = epub_open(&epub, book.path, book.stamp, index_path,
                                        READER_SCRATCH_FILE, &memory.epub);
    rb->remove(READER_SCRATCH_FILE);
    if (watch.stopped)
    {
        /* What there is of the index may lack its contents. */
        if (result == EPUB_OK)
            epub_close(&epub);
        rb->remove(index_path);
        book.state = BOOK_STOPPED;
    }
    else if (result != EPUB_OK)
        fail(result == EPUB_CARD_ERROR ? card_problem() : problems[result]);
    return book.state == BOOK_OPENING;
}

static void get_to_know(void)
{
    if (!read_stamp())
    {
        fail(rb->file_exists(book.path) ? card_problem() : READER_NOT_ON_CARD);
        return;
    }
    if (book.is_epub && !open_epub())
        return;
    book.is_known = true;
    book_rest();
    struct place place = load_place();
    book.trip = (struct trip){ place.chapter, ARRIVE_AT_OFFSET, place.offset, 1, false };
}

void book_work(void)
{
    watch.stopped = false;
    if (book.state == BOOK_OPENING && !book.is_known)
    {
        get_to_know();
        return;
    }
#ifdef READER_PICTURES
    if (book.state == BOOK_OPENING && picture.wanted)
        unpack_picture();
#endif
    while (book.state == BOOK_OPENING)
        make_one_step();
}

void book_rest(void)
{
    if (book.is_epub && book.is_known)
        epub_rest(&epub);
}

void book_close(void)
{
    close_layout();
    trail_clear();
    arrives_by_link = false;
    if (book.is_known && book.is_epub)
        epub_close(&epub);
    book.is_known = false;
    book.state = BOOK_CLOSED;
}
