/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What to say. After a key the screen is drawn once more, unseen, and the
 * texts that fall in the focused target are kept and said. So an app needs no
 * code for it, and what is said can't differ from what is shown. */
#include "ui_internal.h"

#if UI_SPEECH

#define MAX_PIECES   24
#define SETTLE_TICKS (HZ / 5)           /* a held key passes things by */

/* What a target says is made of pieces: the texts drawn in it */
enum piece_kind { DRAWN, VALUE, PICTURE, NAME };
struct piece {
    short x, y;                         /* the middle of its line */
    short text;                         /* where it starts in `texts` */
    unsigned char kind;
    unsigned char result;               /* its number, or 0: the target's */
    bool of_day;
};
static struct piece pieces[MAX_PIECES];
static int piece_count;
static char texts[320];
static int text_length;

/* The unseen draws: the first finds the target, the second reads it */
static enum { NOT_READING, FINDING, READING, WANTS_TEXT } phase;
static int subject;                     /* the target; 0: the whole screen */
static struct rect subject_area;

static bool is_look_due, opening, whole_screen;
static bool looks_again;                /* when what moves has come to rest */
static bool app_spoke;                  /* since the last key */
static bool has_words;                  /* the screen, when it was last read */
static long look_at;
static char said_when_opened[64];       /* after the title and the focus */
static bool times_of_day;

/* What was said last: only what differs is said again */
static struct { int subject, count; unsigned hashes[MAX_PIECES]; } last;
#define NOBODY (-1000)                  /* a subject: say it all again */

/* What is said when it changes, without the focus */
#define MAX_RESULTS 8
static struct rect result_area;
static int result_count;
static unsigned last_results[MAX_RESULTS + 1];

void ui_speech_wipe(void)
{
    rb->memset(texts, 0, sizeof(texts));
    rb->memset(said_when_opened, 0, sizeof(said_when_opened));
    piece_count = text_length = 0;
}

bool ui_speech_is_on(void)
{
    return rb->global_settings->talk_menu;
}

void ui_speech_times_of_day(bool yes)
{
    times_of_day = yes;
}

/* ---- while the screen is drawn unseen ---- */

bool ui_speech_reads(void)
{
    return phase != NOT_READING;
}

bool ui_speech_asks(int id)
{
    if (phase == READING && id == UI_ID_SCREEN)
        has_words = true;
    return phase == READING &&
           id == (whole_screen || !subject ? UI_ID_SCREEN : subject);
}

struct rect ui_speech_area(void)
{
    return subject_area;
}

void ui_speech_target(struct rect r, int id)
{
    if (phase == FINDING && id != 0 && id == subject)
        subject_area = r;
}

void ui_speech_changes(struct rect r)
{
    if (phase != READING || whole_screen || result_count == MAX_RESULTS)
        return;
    result_count++;
    result_area = r;
}

/* A text that the app kept from before is still in the player's language */
static const char *as_spoken(const char *text)
{
    const char *spoken = ui_spoken_text(text);

    return spoken ? spoken : text;
}

static void add_piece(int x, int y, const char *text, enum piece_kind kind,
                      int result)
{
    int room = sizeof(texts) - text_length;

    if (!text || !text[0] || piece_count == MAX_PIECES || room < 2)
        return;
    text = as_spoken(text);
    pieces[piece_count++] = (struct piece){
        .x = x, .y = y, .text = text_length, .kind = kind,
        .result = result, .of_day = times_of_day,
    };
    rb->strlcpy(texts + text_length, text, room);
    text_length += rb->strlen(texts + text_length) + 1;
}

static void read_piece(struct rect r, const char *text, enum piece_kind kind)
{
    int x = rect_mid_x(r), y = rect_mid_y(r);
    /* the first in the line is the one farthest right */
    int place = ui_mirrored ? LCD_WIDTH - x : x;

    if (phase != READING)
        return;
    if (kind != PICTURE && text && text[0])
        has_words = true;
    if (rect_contains(subject_area, x, y))
        add_piece(place, y, text, kind, 0);
    else if (result_count > 0 && kind != PICTURE &&
             rect_contains(result_area, x, y))
        add_piece(place, y, text, kind, result_count);
}

bool ui_speech_text(struct rect r, const char *text)
{
    read_piece(r, text, DRAWN);
    return phase != NOT_READING;
}

void ui_speech_value(struct rect r, const char *text)
{
    read_piece(r, text, VALUE);
}

void ui_speech_hint(const char *select, const char *right)
{
    if (phase != READING || subject || whole_screen)
        return;
    add_piece(0, LCD_HEIGHT, select, VALUE, 0);
    add_piece(LCD_WIDTH, LCD_HEIGHT, right, VALUE, 0);
}

/* At its end: after the text, before what is on the next line */
void ui_speech_state(struct rect r, bool on)
{
    read_piece(rect_cut_right(&r, 1),
               on ? "On" : "Off", VALUE);
}

void ui_speech_icon(struct rect r, enum ui_icon icon)
{
    static const char *const names[UI_ICON_COUNT] = {
        [UI_ICON_BACK] = "Back", [UI_ICON_FORWARD] = "Next",
        [UI_ICON_UP] = "Up", [UI_ICON_DOWN] = "Down",
        [UI_ICON_MORE] = "Menu", [UI_ICON_PLUS] = "Plus",
        [UI_ICON_MINUS] = "Minus", [UI_ICON_CLOSE] = "Close",
        [UI_ICON_CHECK] = "OK", [UI_ICON_PLAY] = "Play",
        [UI_ICON_PAUSE] = "Pause", [UI_ICON_STOP] = "Stop",
        [UI_ICON_RECORD] = "Record", [UI_ICON_PREVIOUS] = "Previous",
        [UI_ICON_NEXT] = "Next", [UI_ICON_SEARCH] = "Search",
        [UI_ICON_TRASH] = "Delete", [UI_ICON_EDIT] = "Edit",
        [UI_ICON_UNDO] = "Undo", [UI_ICON_SETTINGS] = "Settings",
        [UI_ICON_FOLDER] = "Folder", [UI_ICON_FILE] = "File",
        [UI_ICON_BOOKMARK] = "Bookmark", [UI_ICON_STAR] = "Favourite",
        [UI_ICON_LOCK] = "Lock", [UI_ICON_BELL] = "Alarm",
        [UI_ICON_CLOCK] = "Time", [UI_ICON_NOTE] = "Music",
        [UI_ICON_LIGHT] = "Light", [UI_ICON_BLUETOOTH] = "Bluetooth",
    };

    read_piece(r, names[icon], PICTURE);
}

void ui_speech_name(const char *text)
{
    add_piece(0, -1, text, NAME, 0);
}

bool ui_speech_heading(const char *text)
{
    if (phase == NOT_READING || !opening)
        return false;
    has_words = true;
    if (phase == FINDING)
        ui_speak(text, false);
    return true;
}

/* ---- what was read ---- */

/* As one reads: a line from left to right, then the next */
static bool comes_before(const struct piece *piece, const struct piece *other)
{
    if (piece->result != other->result)
        return piece->result < other->result;
    if (abs(piece->y - other->y) > ui_metrics.text / 2)
        return piece->y < other->y;
    return piece->x < other->x;
}

static void sort_pieces(void)
{
    for (int i = 1; i < piece_count; i++) {
        struct piece piece = pieces[i];
        int place = i;

        for (; place > 0 && comes_before(&piece, &pieces[place - 1]); place--)
            pieces[place] = pieces[place - 1];
        pieces[place] = piece;
    }
}

/* Of the target. Values stay: a name doesn't have them */
static void drop_texts(bool (*is_dropped)(const struct piece *piece))
{
    int kept = 0;

    for (int i = 0; i < piece_count; i++)
        if (pieces[i].result || pieces[i].kind == VALUE ||
            pieces[i].kind == NAME ||
             !is_dropped(&pieces[i]))
            pieces[kept++] = pieces[i];
    piece_count = kept;
}

static bool always(const struct piece *piece)
{
    (void)piece;
    return true;
}

/* An icon alone says what a target is for; beside a text it adds nothing */
static bool is_picture(const struct piece *piece)
{
    return piece->kind == PICTURE;
}

static bool has_text(void)
{
    for (int i = 0; i < piece_count; i++)
        if (pieces[i].kind == DRAWN && !pieces[i].result)
            return true;
    return false;
}

static bool is_in_target(const struct piece *piece)
{
    return ui_target_at(piece->x, piece->y) != 0;
}

static bool is_beside_targets(void)
{
    for (int i = 0; i < piece_count; i++)
        if (!is_in_target(&pieces[i]))
            return true;
    return false;
}

static void choose_pieces(void)
{
    sort_pieces();
    if (has_text())
        drop_texts(is_picture);
    if (piece_count > 0 && pieces[0].kind == NAME)
        drop_texts(always);
    else if (whole_screen && is_beside_targets())
        drop_texts(is_in_target);       /* the arrow keys say those */
}

/* A page of text may have moved, and a value in a target stays in place */
static bool was_said(int index, unsigned hash)
{
    if (last.subject != subject)
        return false;
    if (subject)
        return index < last.count && last.hashes[index] == hash;
    for (int i = 0; i < last.count; i++)
        if (last.hashes[i] == hash)
            return true;
    return false;
}

/* They are from `first` on, after the target's own pieces */
static void say_results(int first)
{
    unsigned hashes[MAX_RESULTS + 1] = { 0 };

    for (int i = first; i < piece_count; i++) {
        unsigned *hash = &hashes[pieces[i].result];
        *hash = *hash * 31 + ui_speech_hash(texts + pieces[i].text);
    }
    for (int i = first; i < piece_count; i++) {
        int result = pieces[i].result;
        if (opening || hashes[result] != last_results[result])
            ui_speak(texts + pieces[i].text, pieces[i].of_day);
    }
    memcpy(last_results, hashes, sizeof(hashes));
}

static void say_pieces(void)
{
    unsigned hashes[MAX_PIECES];
    bool all = whole_screen || opening;
    int count = 0;

    while (count < piece_count && !pieces[count].result)
        count++;
    if (!opening)
        say_results(count);     /* what the key did, then where one is */
    for (int i = 0; i < count; i++) {
        const char *text = texts + pieces[i].text;

        hashes[i] = ui_speech_hash(text);
        if (all || (!app_spoke && !was_said(i, hashes[i])))
            ui_speak(text, pieces[i].of_day);
    }
    if (opening)
        say_results(count);
    if (whole_screen)
        return;                 /* the focus is as it was */
    memcpy(last.hashes, hashes, sizeof(hashes));
    last.subject = subject;
    last.count = count;
}

/* ---- when ---- */

static void draw_unseen(int new_phase)
{
    phase = new_phase;
    piece_count = text_length = result_count = 0;
    ui_draw_unseen();
    phase = NOT_READING;
}

static void look(void)
{
    if (ui_focus_shown())
        subject = ui_focus();
    else if (ui_pressed())
        subject = ui_pressed();
    subject_area = (struct rect){ 0, 0, 0, 0 };
    ui_log("look %d", whole_screen ? UI_ID_SCREEN : ui_loggable(subject));
    draw_unseen(FINDING);

    /* a screen to read, not to use, is said as one target */
    if (!ui_has_targets())
        subject = 0;
    if (whole_screen || !ui_has_targets())
        subject_area = (struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT };
    draw_unseen(READING);
    choose_pieces();
    say_pieces();
    if (said_when_opened[0])
        ui_speak(said_when_opened, false);
    said_when_opened[0] = '\0';
    opening = whole_screen = false;
}

void ui_speech_look(bool settle)
{
    is_look_due = true;
    look_at = *rb->current_tick + (settle ? SETTLE_TICKS : 0);
}

void ui_speech_screen_opened(void)
{
    opening = true;
    subject = 0;
    last.subject = NOBODY;
    ui_speech_look(false);
}

void ui_speech_repeat(void)
{
    last.subject = NOBODY;
    ui_speech_look(false);
}

void ui_speech_screen_changes(void)
{
    has_words = false;
}

bool ui_speech_can_say_screen(void)
{
    return ui_speech_is_on() && has_words;
}

void ui_speech_say_screen(void)
{
    whole_screen = true;
    ui_speech_look(false);
}

void ui_speech_key(void)
{
    app_spoke = false;
    ui_speak_cut();
}

void ui_speech_wants_text(void)
{
    phase = WANTS_TEXT;
}

void ui_speech_say_now(const char *text)
{
    phase = NOT_READING;
    ui_speak_now(as_spoken(text));
}

void ui_speech_say(const char *text)
{
    phase = NOT_READING;
    text = as_spoken(text);
    /* the screen that opened says what it is first */
    if (opening)
        rb->strlcpy(said_when_opened, text, sizeof(said_when_opened));
    else {
        app_spoke = true;
        ui_speak(text, times_of_day);
    }
}

void ui_speech_say_shown(const char *text)
{
    if (ui_spoken_text(text) || !ui_texts_are_translated()) {
        ui_speech_say(text);
    } else {
        app_spoke = true;
        ui_speak_shown_now(text);
    }
}

static void look_if_on(void)
{
    is_look_due = false;
    if (ui_speech_is_on())
        look();
    else
        opening = whole_screen = false;
}

/* In the dark no frames are drawn, and what moves is followed here */
static bool is_at_rest(void)
{
    if (ui_is_dark() && ui_is_animating() &&
        !TIME_BEFORE(*rb->current_tick, look_at)) {
        look_at = *rb->current_tick + SETTLE_TICKS;
        ui_draw_unseen();
    }
    return !ui_is_animating();
}

void ui_speech_run(void)
{
    /* what is to be drawn stays so until the display is on again */
    if (is_look_due && (!ui_damage_pending() || ui_is_dark()) &&
        !TIME_BEFORE(*rb->current_tick, look_at)) {
        look_if_on();
        looks_again = ui_speech_is_on() && ui_is_animating();
        look_at = *rb->current_tick + SETTLE_TICKS;
    } else if (looks_again && is_at_rest()) {
        looks_again = false;
        look_if_on();
    }
    ui_speak_next();
}

int ui_speech_wait(void)
{
    int wait = ui_speak_wait(), look = MAX(look_at - *rb->current_tick, 0);

    if (is_look_due)
        return look;
    if (looks_again && ui_is_dark())
        return wait < 0 ? look : MIN(wait, look);
    return wait;
}

#endif /* UI_SPEECH */
