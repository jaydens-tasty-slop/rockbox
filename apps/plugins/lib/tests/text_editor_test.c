/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A text in Text Editor: a cut at any write, a full card or one that fails for
 * a moment leaves the old text or the new one. */
#include "screens.h"
#include "../../text_editor.c"
#define APP_TEXTS text_editor_texts
#define APP_TEXTS_H "plugintexts/text_editor.h"
#include "../../testing/texts.c"

#define TEXT_FILE "/a text.txt"
#define UPPER_LINE "A new line"

#define LEAVE(choice) { KEY, ACTION_STD_CANCEL, NULL }, { MENU, choice }
#define INSERT_ABOVE 3, "Insert Above"
#define SAVE_AND_EXIT 4, "Save and Exit"
#define IGNORE 5, "Ignore Changes and Exit"

enum { NEITHER, OLD, NEW, NO_FILE };
enum { MOST_BYTES = sizeof(plugin_memory) };

static long failures, tried;
static const char *what;
static long when;
static int length, lines;
static const char *line_end;
static unsigned char before[CARD_IMAGE], empty_card[CARD_IMAGE];
static char old_text[MOST_BYTES], new_text[MOST_BYTES + 100];

/* The translation, at the end of the plugin buffer */
enum { TEXTS_BYTES = 2000, TEXTS_BYTE = 0xa5 };
static char *const texts = plugin_memory + sizeof(plugin_memory) - TEXTS_BYTES;

void *ui_plugin_memory(size_t *size)
{
    memset(texts, TEXTS_BYTE, TEXTS_BYTES);
    *size = sizeof(plugin_memory) - TEXTS_BYTES;
    return plugin_memory;
}

static bool texts_are_whole(void)
{
    for (int i = 0; i < TEXTS_BYTES; i++)
        if ((unsigned char)texts[i] != TEXTS_BYTE)
            return false;
    return true;
}

static void check(bool is_good, const char *wanted)
{
    tried++;
    if (is_good || failures++ >= 20)
        return;
    printf("FAILED: %s: %s, at %ld, %d calls, %d lines\n", what, wanted, when,
           length, lines);
}

static void make_texts(void)
{
    old_text[0] = '\0';
    for (int i = 0; i < lines; i++)
        sprintf(old_text + strlen(old_text), "%sLine %d of the text",
                i ? line_end : "", i);
    sprintf(new_text, UPPER_LINE "%s%s", lines ? line_end : "", old_text);
}

static int put_text(void)
{
    int file = open(TEXT_FILE, O_WRONLY | O_CREAT | O_TRUNC);

    write(file, old_text, strlen(old_text));
    close(file);
    return OLD;
}

/* As the editor finds it at its next start */
static int look_at_text(void)
{
    static char found[MOST_BYTES + 200];
    static const struct input inputs[] = {
        { KEY, ACTION_STD_CANCEL, NULL } };
    int file, size;

    set_inputs(inputs);
    plugin_start(TEXT_FILE);
    if (file_exists(TEXT_FILE UI_FILE_UNFINISHED))
        return NEITHER;
    file = open(TEXT_FILE, O_RDONLY);
    if (file < 0)
        return NO_FILE;
    size = read(file, found, sizeof(found));
    close(file);
    return size == (int)strlen(old_text) && !memcmp(found, old_text, size) ? OLD
         : size == (int)strlen(new_text) && !memcmp(found, new_text, size) ? NEW
         : NEITHER;
}

static void fail_from_now(void)
{
    if (length)
        failing_calls = (struct calls){ calls + when, calls + when + length };
}

/* NEW: the editor has left, OLD: it says that nothing was saved and stays */
static int add_line(void)
{
    static const struct input inputs[] = {
        { KEY, ACTION_STD_MENU, NULL }, { MENU, INSERT_ABOVE },
        { TYPE, 0, UPPER_LINE }, LEAVE(SAVE_AND_EXIT), LEAVE(IGNORE) };

    before_leaving = fail_from_now;
    set_inputs(inputs);
    plugin_start(TEXT_FILE);
    failing_calls = (struct calls){ 0, 0 };
    return next_input == inputs + ARRAYLEN(inputs) ? OLD : NEW;
}

/* The keyboard opens at once; the file's name is asked for when leaving */
static int write_new_text(void)
{
    static const struct input inputs[] = {
        { TYPE, 0, UPPER_LINE }, LEAVE(SAVE_AND_EXIT), { TYPE, 0, TEXT_FILE } };

    set_inputs(inputs);
    plugin_start(NULL);
    return next_input == inputs + ARRAYLEN(inputs) ? NEW : NEITHER;
}

static void try_new_text(void)
{
    char row[40];

    line_count = 0;
    check(row_count() == 1, "a row says what to do");
    check(!strcmp(list_get_name_cb(0, NULL, row, sizeof(row)), HOW_TO_BEGIN),
          "that row");
    lines = 0, line_end = "\n";
    make_texts();
    card_put_back(empty_card);
    check(in_child(write_new_text, -1, NULL) == NEW, "it is written");
    check(in_child(look_at_text, -1, NULL) == NEW, "it is saved");
}

/* The text can't be read whole: it isn't opened, so it can't be saved */
static int open_badly(void)
{
    static const struct input inputs[] = { { KEY, ACTION_STD_CANCEL, NULL } };

    alarm(20);
    set_inputs(inputs);
    fail_from_now();
    plugin_start(TEXT_FILE);
    failing_calls = (struct calls){ 0, 0 };
    return next_input == inputs || line_count == lines ? OLD : NEITHER;
}

static void try_text(void)
{
    static const int lengths[] = { 1, 3, 8, 30, 100000 };
    int result, found, olds = 0, news = 0;
    long writes;

    make_texts();
    length = 0, when = 0;
    what = "a text";
    card_put_back(empty_card);
    in_child(put_text, -1, NULL);
    card_copy(before);
    check(in_child(look_at_text, -1, NULL) == OLD, "it is read");
    check(in_child(add_line, -1, &writes) == NEW, "it is saved");
    check(in_child(look_at_text, -1, NULL) == NEW, "the new one is read");

    what = "a cut";
    for (when = 0; when < writes; when++) {
        card_put_back(before);
        in_child(add_line, when, NULL);
        found = in_child(look_at_text, -1, NULL);
        check(found == OLD || found == NEW, "the old or the new text");
        check(!card_problem(), "the card");
        olds += found == OLD, news += found == NEW;
    }

    what = "a call fails";
    for (unsigned i = 0; i < ARRAYLEN(lengths); i++)
        for (when = 0; when < 100; when++) {
            length = lengths[i];
            card_put_back(before);
            result = in_child(add_line, -1, NULL);
            found = in_child(look_at_text, -1, NULL);
            check(result == NEW ? found == NEW : found == OLD || found == NEW,
                  "what it said");
            card_put_back(before);
            check(in_child(open_badly, -1, NULL) == OLD, "half a text");
        }
    what = "every call fails";
    length = INT_MAX;
    for (when = 0; when < 20; when++) {
        card_put_back(before);
        check(in_child(open_badly, -1, NULL) == OLD, "it comes to an end");
    }
    length = 0;

    what = "a full card";
    for (when = 0; when < 100; when += lines > 30 ? 1 : 5) {
        card_put_back(before);
        card_fill(when);
        result = in_child(add_line, -1, NULL);
        found = in_child(look_at_text, -1, NULL);
        check(result == NEW ? found == NEW : found == OLD, "what it said");
    }
    printf("%d lines: %ld cuts, %d old, %d new\n", lines, writes, olds, news);
}

/* ---- a text that just fits in the memory, or just not ---- */

enum { SPARE = 0x400 };                 /* what the editor wants beside it */

static bool took_audio_buffer;

static void *no_audio_buffer(size_t *size)
{
    took_audio_buffer = true;
    *size = 0;
    return NULL;
}

/* Lines of 50 bytes, the last one longer */
static void make_long_text(int bytes)
{
    line_end = "\n";
    memset(old_text, 'x', bytes);
    for (lines = 1; lines * 50 < bytes - 50; lines++)
        old_text[lines * 50 - 1] = '\n';
    old_text[bytes] = '\0';
    sprintf(new_text, UPPER_LINE "\n%s", old_text);
}

/* NEW, and OLD if the translation had to go for it. The new line is written
 * only if the editor has read the whole text. */
static int edit_long_text(void)
{
    screens.plugin_get_audio_buffer = no_audio_buffer;
    int result = add_line();
    return took_audio_buffer || result != NEW ? NEITHER
         : texts_are_whole() ? NEW : OLD;
}

static int open_too_long(void)
{
    static const struct input inputs[] = { { KEY, ACTION_STD_CANCEL, NULL } };

    screens.plugin_get_audio_buffer = no_audio_buffer;
    set_inputs(inputs);
    return plugin_start(TEXT_FILE) == PLUGIN_ERROR && took_audio_buffer &&
           next_input == inputs ? OLD : NEITHER;
}

static void try_long_texts(void)
{
    const int most = sizeof(plugin_memory) - SPARE - 1;
    const struct { int bytes, result; const char *what; } tries[] = {
        { most - TEXTS_BYTES, NEW, "a text beside the translation" },
        { most - TEXTS_BYTES + SPARE, OLD, "a text without the translation" },
        { most, OLD, "the longest text" },
    };

    for (unsigned i = 0; i < ARRAYLEN(tries); i++) {
        what = tries[i].what;
        make_long_text(tries[i].bytes);
        card_put_back(empty_card);
        in_child(put_text, -1, NULL);
        check(in_child(edit_long_text, -1, NULL) == tries[i].result,
              "its place");
        check(in_child(look_at_text, -1, NULL) == NEW, "it is saved");
    }
    what = "a text that is too long";
    make_long_text(most + 1);
    card_put_back(empty_card);
    in_child(put_text, -1, NULL);
    check(in_child(open_too_long, -1, NULL) == OLD, "it isn't opened");
    check(in_child(look_at_text, -1, NULL) == OLD, "it stays as it is");
}

int main(void)
{
    static const struct { int lines; const char *end; } texts[] = {
        { 1, "\n" }, { 30, "\r\n" }, { 700, "\n" } };

    card_make();
    card_copy(empty_card);
    what = "a new text";
    try_new_text();
    for (unsigned i = 0; i < ARRAYLEN(texts); i++) {
        lines = texts[i].lines, line_end = texts[i].end;
        try_text();
    }
    try_long_texts();
    printf("text_editor: %ld checks, %ld failed\n", tried, failures);
    return failures != 0;
}
