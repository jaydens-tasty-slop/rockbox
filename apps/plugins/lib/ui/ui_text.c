/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_internal.h"
#include "ui_linebreak.h"

#define ELLIPSIS "..."

const char *(*ui_order_line)(const char *line);

#ifdef HAVE_LCD_PALETTE
__attribute__((weak))                   /* an app may have ui_kept_widths.h */
#endif
int ui_text_width(const char *text)
{
    int width, height;

    rb->font_getstringsize(text, &width, &height, FONT_UI);
    return width;
}

#ifdef HAVE_LCD_PALETTE
#define draw_text ui_text_line          /* the core can't draw on a band */
#else
/* The core draws the text. Its soft edges must land once on the pixels in
 * the clip and not at all outside, so the viewport is the clip. */
static void draw_text(int x, int y, const char *text, ui_color color)
{
    struct rect clip = ui_clip_get();
    struct viewport vp = *rb->lcd_set_viewport(NULL);

    vp.x = clip.x;
    vp.y = clip.y;
    vp.width = clip.w;
    vp.height = clip.h;
    rb->lcd_set_viewport(&vp);
    rb->lcd_set_drawmode(DRMODE_FG);
    rb->lcd_set_foreground(ui_native_color(color));
    rb->lcd_putsxy(x - clip.x, y - clip.y, text);
    rb->lcd_set_viewport(NULL);
}

void ui_text_picture(fb_data *pixels, int width, int rows, const char *text,
                     int top)
{
    struct frame_buffer_t buffer = {
        .fb_ptr = pixels, .stride = width, .elems = width * rows,
    };
    struct viewport viewport = {
        .width = width, .height = rows, .font = FONT_UI,
        .drawmode = DRMODE_FG, .buffer = &buffer,
        .fg_pattern = LCD_WHITE, .bg_pattern = LCD_BLACK,
    };

    memset(pixels, 0, width * rows * sizeof(fb_data));      /* black */
    rb->lcd_set_viewport(&viewport);
    rb->lcd_putsxy(0, -top, text);
    rb->lcd_set_viewport(NULL);
}
#endif

#define LONGEST_LINE 95     /* bytes */

/* The number of bytes of UTF-8 text, whole characters, whose width with
 * `suffix` after them is at most `width` */
static int bytes_that_fit(const char *text, const char *suffix, int width)
{
    int left = width - ui_text_width(suffix);

    if (left < 0)
        return 0;
    return rb->font_measurestring(text, LONGEST_LINE - 3 - rb->strlen(suffix),
                                  left, NULL, NULL, FONT_UI);
}

/* Of its width; the font can still be read well, the larger the better */
#define NARROWEST_PERCENT (ui_has_large_font() ? 50 : UI_TIGHT_TOUCH ? 64 : 100)

int ui_text_least_width(const char *text)
{
    return (ui_text_width(text) * NARROWEST_PERCENT + 99) / 100;
}

static void draw_text_within(int x, int y, const char *text, int width,
                             int room, ui_color color)
{
    if (ui_is_short_of_room() && width > room)
        ui_text_line_narrow(x, y, text, room * 100 / width, color);
    else
        draw_text(x, y, text, color);
}

int ui_aligned(struct rect r, int width, enum ui_align align)
{
    if (align == UI_CENTER)
        return r.x + (r.w - width) / 2;
    return (align == UI_RIGHT) == ui_mirrored ? r.x : r.x + r.w - width;
}

void ui_text(struct rect r, const char *text, ui_color color,
             enum ui_align align)
{
    char shortened[100];
    int room = r.w * 100 / NARROWEST_PERCENT;

    if (UI_SPEECH && ui_speech_text(r, text))
        return;
    ui_fit_line(r, text, align);
    if (!ui_visible(r) || !text[0])
        return;

    int width = ui_text_width(text);

    ui_log_text(width > room ? "cut" : "text", text);
    if (width > room) {
        int length = bytes_that_fit(text, ELLIPSIS, room);
        if (ui_is_short_of_room() && length == 0)      /* dots alone */
            return;
        if (rb->snprintf(shortened, sizeof(shortened), "%.*s%s", length, text,
                         ELLIPSIS) >= (int)sizeof(shortened))
            ui_log_limit("ui_text");
        text = shortened;
        width = ui_text_width(text);
    }

    if (ui_order_line)
        text = ui_order_line(text);
    draw_text_within(ui_aligned(r, MIN(width, r.w), align),
                     r.y + (r.h - ui_metrics.text) / 2, text, width, r.w,
                     color);
}

static bool ends_word(const char *text)
{
    unsigned char first = text[0];

    /* Chinese and Japanese have no spaces, and break between any two letters:
     * U+3000 to U+9FFF, and the wide forms from U+FF00 */
    return first == '\0' || first == ' ' || first == '\n' ||
           (first >= 0xe3 && first <= 0xe9) ||
           (first == 0xef && (unsigned char)text[1] >= 0xbc);
}

/* The length of the first word if it is at most `widest`, else 0: then it is
 * broken after the last letter that fits */
static int whole_word_length(const char *text, int widest)
{
    char word[LONGEST_LINE + 1];
    int length = 0;

    for (; !ends_word(text + length); length++) {
        if (length == LONGEST_LINE)
            return 0;
        word[length] = text[length];
    }
    word[length] = '\0';
    return ui_text_width(word) <= widest ? length : 0;
}

static int first_letter_length(const char *text)
{
    int length = 1;

    while (ui_utf8_is_inside(text + length))
        length++;
    return length;
}

/* A word alone on its line can be up to `widest`, for ui_text() to make
 * narrower */
static int line_length(const char *text, int width, int widest)
{
    int fits = bytes_that_fit(text, "", width);
    const char *newline = rb->strchr(text, '\n');

    if (newline && newline - text <= fits)
        return newline - text;
    int end;

    if (text[fits] == '\0')
        return fits;
    end = ui_line_break(text, fits);
    if (end == fits && widest > width && text[fits] != ' ')
        end = MAX(fits, whole_word_length(text, widest));
    return end > 0 ? end : first_letter_length(text);
}

int ui_line_length(const char *text, int width)
{
    return line_length(text, width, width);
}

/* Where the lines of the texts last broken end: a text is measured before it
 * is drawn, and drawn once for each strip where the screen has few colours */
#define KEPT_LINES 24       /* what comes after them is broken each time */
static struct layout {
    unsigned hash;
    short width, widest;
    unsigned char count;
    unsigned char lengths[KEPT_LINES];
} layouts[4];

static struct layout *find_layout(const char *text, int width, int widest)
{
    static unsigned char oldest;
    unsigned hash = ui_text_hash(text);

    for (int i = 0; i < (int)ARRAYLEN(layouts); i++)
        if (layouts[i].hash == hash && layouts[i].width == width &&
            layouts[i].widest == widest)
            return &layouts[i];

    struct layout *layout = &layouts[oldest++ % ARRAYLEN(layouts)];
    *layout = (struct layout){ .hash = hash, .width = width,
                                .widest = widest };
    return layout;
}

/* The length of line number `line`, which starts at `text` */
static int kept_line_length(struct layout *layout, int line, const char *text)
{
    if (line < layout->count)
        return layout->lengths[line];

    int length = line_length(text, layout->width, layout->widest);
    if (line == layout->count && line < KEPT_LINES)
        layout->lengths[layout->count++] = length;
    return length;
}

/* A text in a large font with more lines than there is room for has longer
 * ones, which ui_text() then makes narrower */
static int percent_to_break_at(struct rect r, const char *text)
{
    if (!ui_has_large_font() || ui_text_wrapped_height(r.w, text) <= r.h)
        return 100;
    return NARROWEST_PERCENT;
}

/* Lay the text out in r, in lines that ui_text() makes `percent` as wide;
 * draw it if `color` is given. Returns the height. */
static int wrap(struct rect r, const char *text, int percent,
                const ui_color *color, enum ui_align align)
{
    int widest = ui_has_large_font() ? NARROWEST_PERCENT : percent;
    struct layout *layout = find_layout(text, r.w * 100 / percent,
                                        r.w * 100 / widest);
#ifdef SIMULATOR
    const char *whole = text;
#endif
    char line[LONGEST_LINE + 1];
    int line_height = ui_metrics.text + ui_metrics.text / 8;
    int height = 0;

    /* said as a whole, not line by line; its height is still wanted */
    if (UI_SPEECH && color &&
        ui_speech_text((struct rect){ r.x, r.y, r.w, ui_metrics.text }, text))
        color = NULL;
    for (int i = 0; *text && height + ui_metrics.text <= r.h; i++) {
        int length = kept_line_length(layout, i, text);

        /* dots at the end of the last line that has room say there is more */
        if (color && ui_has_large_font() && text[length] &&
            height + line_height + ui_metrics.text > r.h) {
            ui_text((struct rect){ r.x, r.y + height, r.w, ui_metrics.text },
                    text, *color, align);
            text += length;
            break;
        }
        if (color) {
            memcpy(line, text, length);
            line[length] = '\0';
            ui_text((struct rect){ r.x, r.y + height, r.w, ui_metrics.text },
                    line, *color, align);
        }
        height += line_height;
        text += length;
        if (*text == ' ' || *text == '\n')
            text++;
    }
    if (color)
        ui_fit_lines_left(r, whole, text);
    return height;
}

int ui_text_wrapped(struct rect r, const char *text, ui_color color,
                    enum ui_align align)
{
    return wrap(r, text, percent_to_break_at(r, text), &color, align);
}

int ui_text_wrapped_height(int width, const char *text)
{
    return wrap((struct rect){ 0, 0, width, INT_MAX / 2 }, text, 100,
                NULL, UI_LEFT);
}

int ui_text_wrapped_least_height(int width, const char *text)
{
    return wrap((struct rect){ 0, 0, width, INT_MAX / 2 }, text,
                ui_has_large_font() ? NARROWEST_PERCENT : 100, NULL, UI_LEFT);
}
