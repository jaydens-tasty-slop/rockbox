/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where the library ends the lines of a text, and which it makes narrower to
 * keep a word whole. In this font every letter is 10 pixels wide. */
#include "../../testing/check.h"
#include "../ui/ui_internal.h"
#include "../ui/ui_kept_widths.h"

#define LETTER 10
#define LARGE 27        /* pixels: a font for eyes that need it */
#define NORMAL 14

struct ui_colors ui_colors;
struct ui_metrics ui_metrics;
bool ui_mirrored;

static char drawn[512];                 /* with a / between lines */
static int narrowest;                   /* percent, of those lines */

/* ---- the player ---- */

static struct font fonts[2], *ui_font = fonts;
static int letter_width = LETTER;
static int times_measured;

static struct font *get_font(int font) { (void)font; return ui_font; }

static bool starts_letter(char byte) { return (byte & 0xc0) != 0x80; }

static int measure(const char *text, size_t most_bytes, size_t most_width,
                   int *width, int *height, int font)
{
    size_t bytes = 0, used = 0;

    (void)height; (void)font;
    while (text[bytes] && bytes < most_bytes && used + letter_width <= most_width) {
        used += letter_width;
        do
            bytes++;
        while (!starts_letter(text[bytes]));
    }
    if (width)
        *width = used;
    return bytes;
}

static int get_size(const char *text, int *width, int *height, int font)
{
    times_measured++;
    *height = ui_metrics.text;
    measure(text, SIZE_MAX, SIZE_MAX, width, NULL, font);
    return 1;
}

const struct text_api text_api = { get_font, get_size, measure, snprintf, strlen,
                                   strchr };

/* ---- the rest of the library ---- */

void ui_text_line_narrow(int x, int y, const char *text, int percent,
                         ui_color color)
{
    (void)x; (void)y; (void)color;
    CHECK(starts_letter(text[0]));
    if (drawn[0])
        strcat(drawn, "/");
    strcat(drawn, text);
    narrowest = MIN(narrowest, percent);
}

void ui_text_run(int x, int y, const char *text, int font, bool slanted,
                 ui_color color)
{
    (void)font; (void)slanted;
    ui_text_line_narrow(x, y, text, 100, color);
}

bool ui_visible(struct rect r) { (void)r; return true; }

/* ---- the test ---- */

/* `letters` to a line, and `lines` of them */
static void check(int letters, int lines, const char *text, const char *wanted,
                  int percent)
{
    struct rect r = { 0, 0, letters * LETTER,
                      lines * (ui_metrics.text + ui_metrics.text / 8) };

    drawn[0] = '\0';
    narrowest = 100;
    ui_text_wrapped(r, text, 0, UI_LEFT);
    CHECK_TEXT(drawn, wanted);
    CHECK_NUMBER(narrowest, percent);
}

static void check_large_font(void)
{
    ui_metrics.text = LARGE;
    check(8, 5, "Ein Buch lesen", "Ein Buch/lesen", 100);
    /* a word stays whole while it can be read: 21 letters, 42 bytes */
    check(12, 5, "Да достопримечательности", "Да/достопримечательности", 57);
    check(10, 5, "Да, воспроизведение музыки", "Да,/воспроизведение/музыки",
          66);
    /* else it is broken, and never within a letter */
    check(10, 5, "Да достопримечательности", "Да/достоприме/чательности",
          90);
    check(4, 9, "воспроизведение", "восп/роиз/ведение", 57);
    /* a sentence without spaces isn't a word */
    check(5, 9, "请把音乐文件复制到存储卡上",
          "请把音乐文/件复制到存/储卡上", 100);
    check(5, 9, "音楽をカードにコピー", "音楽をカー/ドにコピー", 100);
    /* a name in one stays whole */
    check(5, 9, "Bluetooth设备", "Bluetooth/设备", 55);
}

static void check_no_room(void)
{
    ui_metrics.text = LARGE;
    /* narrower as there are too many lines, but no more than can be read */
    check(6, 3, "Да воспроизведение музыки", "Да/воспроизведе/ние музыки",
          50);
    check(6, 1, "воспроизведение", "воспроизв...", 50);
    check(5, 2, "请把音乐文件复制到存储卡上",
          "请把音乐文件复制到存/储卡上", 50);
}

static void check_normal_font(void)
{
    ui_metrics.text = NORMAL;
    check(12, 5, "Да достопримечательности", "Да/достопримеча/тельности",
          100);
    check(5, 9, "请把音乐文件复制到存储卡上",
          "请把音乐文/件复制到存/储卡上", 100);
}

/* The core draws a question's lines: it can't make them narrower */
static void check_question(void)
{
    ui_metrics.text = LARGE;
    CHECK_NUMBER(ui_line_length("Lautstärke", 8 * LETTER), 9);
    CHECK_NUMBER(ui_line_length("воспроизведение", 5 * LETTER), 10);
    CHECK_NUMBER(ui_line_length("音楽", 1), 3);
}

static void check_width(const char *text, int width, int measured)
{
    times_measured = 0;
    CHECK_NUMBER(ui_text_width(text), width);
    CHECK_NUMBER(times_measured, measured);
}

/* A width is kept for the text and the font it was measured with */
static void check_kept_widths(void)
{
    char text[] = "Space";

    check_width(text, 50, 1);
    check_width(text, 50, 0);
    strcpy(text, "OK");                 /* in the same place */
    check_width(text, 20, 1);
    check_width("Space", 50, 0);
    check_width("", 0, 1);
    check_width("", 0, 0);

    ui_font = &fonts[1];
    letter_width = 2 * LETTER;
    check_width("Space", 100, 1);
    /* another size of it, in the same place */
    letter_width = LETTER;
    ui_metrics.text++;
    check_width("Space", 50, 1);
    ui_font = fonts;
}

int main(void)
{
    check_kept_widths();
    check_large_font();
    check_no_room();
    check_normal_font();
    check_question();
    return check_result();
}
