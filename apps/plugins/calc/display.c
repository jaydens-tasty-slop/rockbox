/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "display.h"
#include "label.h"
#include "number.h"
#include "token.h"

/* ---- tokens ---- */

const char *token_label(char token)
{
    static const char *const labels[] = {
        [TOKEN_SIN] = "sin(", [TOKEN_COS] = "cos(", [TOKEN_TAN] = "tan(",
        [TOKEN_ASIN] = "asin(", [TOKEN_ACOS] = "acos(",
        [TOKEN_ATAN] = "atan(", [TOKEN_LN] = "ln(", [TOKEN_LOG] = "log(",
        [TOKEN_SQUARE_ROOT] = SIGN_ROOT "(",
        [TOKEN_CUBE_ROOT] = SIGN_CUBE_ROOT "(", [TOKEN_ABS] = "abs(",
        [TOKEN_ROOT] = LABEL_RAISE "y" LABEL_RAISE SIGN_ROOT,
        [TOKEN_MODULO] = "mod", [TOKEN_COMBINATIONS] = "nCr",
        [TOKEN_PERMUTATIONS] = "nPr",
        [TOKEN_SQUARED] = LABEL_RAISE "2", [TOKEN_CUBED] = LABEL_RAISE "3",
        [TOKEN_RECIPROCAL] = LABEL_RAISE "-1",
        [TOKEN_PI] = SIGN_PI, [TOKEN_EULER] = "e", [TOKEN_ANSWER] = "Ans",
        [TOKEN_STORE] = SIGN_STORE,
    };
    static char itself[2];

    if (token > 0 && token <= TOKEN_STORE)
        return labels[(int)token];
    switch (token) {
    case '*':
        return SIGN_TIMES;
    case '/':
        return SIGN_DIVIDE;
    case '-':
        return SIGN_MINUS;
    case '+':
        return SIGN_PLUS;
    default:
        itself[0] = token;
        ui_number_signs(itself);    /* the point */
        return itself;
    }
}

/* ---- expressions ---- */

/* How far token `index` is from the end of its number's whole digits, if it
 * is one of them; else 0 */
static int whole_digits_left(const char *tokens, int index)
{
    int start = index, end = index;

    while (start > 0 && token_kind(tokens[start - 1]) == KIND_NUMBER)
        start--;
    while (tokens[end] >= '0' && tokens[end] <= '9')
        end++;
    /* a point or an E before it: these are other digits */
    for (int i = start; i < index; i++)
        if (tokens[i] == '.' || tokens[i] == TOKEN_EXPONENT)
            return 0;
    /* E-7: the sign parts it from its number */
    if (start > 1 && tokens[start - 1] == '-' &&
        tokens[start - 2] == TOKEN_EXPONENT)
        return 0;
    return end - index;
}

static bool thousands_end(const char *tokens, int index)
{
    int left = whole_digits_left(tokens, index);

    return left > 1 && (left - 1) % 3 == 0;
}

/* "" where the language has none */
static const char *thousands_sign(void)
{
    static char sign[2];

    sign[0] = ',';
    ui_number_signs(sign);
    return sign;
}

static bool is_spaced(const char *tokens, int index)
{
    char before = index > 0 ? tokens[index - 1] : TOKEN_END;

    switch (token_kind(tokens[index])) {
    case KIND_STORE:
        return true;
    case KIND_BINARY:           /* but not a sign, nor a power */
        return !token_wants_value(before) && before != TOKEN_EXPONENT &&
               tokens[index] != '^' && tokens[index] != TOKEN_ROOT;
    default:
        return false;
    }
}

static int operator_space(void)
{
    return ui_metrics.text / 5;
}

static int token_width(const char *tokens, int index)
{
    int width = label_width(token_label(tokens[index]));

    if (is_spaced(tokens, index))
        width += 2 * operator_space();
    if (thousands_end(tokens, index))
        width += ui_text_width(thousands_sign());
    return width;
}

static int width_of_first(const char *tokens, int count)
{
    int width = 0;

    for (int i = 0; tokens[i] && i < count; i++)
        width += token_width(tokens, i);
    return width;
}

int expression_width(const char *tokens)
{
    return width_of_first(tokens, INT_MAX);
}

static int cursor_width(void)
{
    return UI_SMALL ? 1 : 2;
}

/* The tokens make way for the cursor, so that it touches neither */
static int cursor_space(void)
{
    return cursor_width() + 2;
}

/* Where the line begins, left of the rectangle if it is too long */
static int line_start(struct rect r, const char *tokens, int cursor)
{
    int width = expression_width(tokens) +
                (cursor == EXPRESSION_NO_CURSOR ? 0 : cursor_space());
    int hidden = width - r.w;

    if (hidden <= 0)
        return r.x - hidden;
    if (cursor == EXPRESSION_NO_CURSOR)
        return r.x - hidden;
    /* some of what comes after the cursor stays in view */
    int wanted = width_of_first(tokens, cursor) - r.w * 3 / 4;
    return r.x - MAX(MIN(wanted, hidden), 0);
}

static void draw_token(struct rect r, const char *tokens, int index,
                       ui_color color)
{
    if (is_spaced(tokens, index))
        r.x += operator_space();
    label_draw(r, token_label(tokens[index]), color, UI_LEFT);
    if (thousands_end(tokens, index)) {
        const char *sign = thousands_sign();

        ui_text(rect_cut_right(&r, ui_text_width(sign)), sign, color, UI_LEFT);
    }
}

/* The numbers whole, with the signs between them */
static void say_expression(struct rect r, const char *tokens)
{
    char words[160] = "";

    for (; *tokens; tokens++) {
        bool in_number = token_kind(*tokens) == KIND_NUMBER;

        if (*tokens == TOKEN_EXPONENT)
            rb->strlcat(words, " \xc3\x97 10^", sizeof(words));
        else
            label_add_words(words, sizeof(words), token_label(*tokens));
        if (!in_number || token_kind(tokens[1]) != KIND_NUMBER)
            rb->strlcat(words, " ", sizeof(words));
    }
    ui_spoken(r, words);
}

/* `start`: the line's left end, which may be left of r */
static void draw_line(struct rect r, const char *tokens, int cursor, int start,
                      ui_color color)
{
    struct rect previous = ui_clip(rect_inset(r, -1, 0));
    struct rect place = r;
    bool mirrored = ui_mirror_pause();

    if (ui_is_read())
        say_expression(r, tokens);
    place.x = start;
    for (int i = 0; !ui_is_read(); i++, place.x += place.w) {
        if (i == cursor) {
            ui_fill((struct rect){ place.x + 1, r.y, cursor_width(), r.h },
                    ui_colors.accent);
            place.x += cursor_space();
        }
        if (!tokens[i])
            break;
        place.w = token_width(tokens, i);
        if (rect_overlaps(place, r))
            draw_token(place, tokens, i, color);
    }
    ui_mirror_resume(mirrored);
    ui_clip_restore(previous);
}

void expression_draw(struct rect r, const char *tokens, int cursor,
                     ui_color color)
{
    draw_line(r, tokens, cursor, line_start(r, tokens, cursor), color);
}

void expression_draw_left(struct rect r, const char *tokens, ui_color color)
{
    draw_line(r, tokens, EXPRESSION_NO_CURSOR, r.x, color);
}

int expression_cursor_at(struct rect r, const char *tokens, int cursor, int x)
{
    int left = line_start(r, tokens, cursor), index = 0;

    while (tokens[index]) {
        int width = token_width(tokens, index);
        if (index == cursor)
            left += cursor_space();
        if (x < left + width / 2)
            break;
        left += width;
        index++;
    }
    return index;
}

/* ---- results ---- */

/* "1.5E-20" is drawn as 1.5 x 10 and a small -20 above; sizes in percent of
 * the height of the digits */
#define TEN_SIZE        60
#define EXPONENT_SIZE   45
#define TIMES_SIZE      40

struct number_parts { char digits[36]; const char *exponent; };

static struct number_parts split_number(const char *text)
{
    struct number_parts parts = { .exponent = NULL };
    char *e;

    rb->strlcpy(parts.digits, text, sizeof(parts.digits));
    e = rb->strchr(parts.digits, 'E');
    if (e) {
        *e = '\0';
        parts.exponent = text + (e - parts.digits) + 1;
    }
    ui_number_signs(parts.digits);
    return parts;
}

static int number_width(const struct number_parts *parts, int height)
{
    int width = ui_digits_width(height, parts->digits);

    if (parts->exponent)
        width += height * (TIMES_SIZE + 30) / 100 +
                 ui_digits_width(height * TEN_SIZE / 100, "10 ") +
                 ui_digits_width(height * EXPONENT_SIZE / 100,
                                 parts->exponent);
    return width;
}

/* Cut `height` percent digits off the left of what is left of the number */
static void draw_part(struct rect *rest, const char *digits, int height,
                      bool at_top, ui_color color)
{
    struct rect part = rect_cut_left(rest, ui_digits_width(height, digits));

    if (!at_top)
        part.y += part.h - height;
    part.h = height;
    ui_digits(part, digits, color, UI_LEFT);
}

#if UI_SPEECH
void number_add_words(char *words, size_t size, const char *text)
{
    struct number_parts parts = split_number(text);

    rb->strlcat(words, parts.digits, size);
    if (parts.exponent) {
        rb->strlcat(words, " \xc3\x97 10^", size);
        rb->strlcat(words, parts.exponent, size);
    }
}

#endif

static void say_number(struct rect r, const char *text)
{
    char words[NUMBER_TEXT_SIZE + 8] = "";

    number_add_words(words, sizeof(words), text);
    ui_spoken(r, words);
}

/* From the left end of r on */
static void draw_parts(struct rect r, const struct number_parts *parts,
                       ui_color color)
{
    int height = r.h, bottom = rect_bottom(r);

    draw_part(&r, parts->digits, height, false, color);
    if (!parts->exponent)
        return;
    int times = height * TIMES_SIZE / 100;
    rect_cut_left(&r, height * 15 / 100);
    struct rect sign = rect_cut_left(&r, times);
    label_draw_sign((struct rect){ sign.x, bottom - times * 5 / 4, times,
                                   times },
                    SIGN_TIMES[0], times, MAX(times / 8, 1), color);
    rect_cut_left(&r, height * 15 / 100);
    draw_part(&r, "10 ", height * TEN_SIZE / 100, false, color);
    draw_part(&r, parts->exponent, height * EXPONENT_SIZE / 100, true, color);
}

void number_draw(struct rect r, const char *text, ui_color color)
{
    struct number_parts parts = split_number(text);
    int height = r.h, bottom = rect_bottom(r);

    if (ui_is_read()) {
        say_number(r, text);
        return;
    }

    while (height > 6 && number_width(&parts, height) > r.w)
        height--;
    r.x = ui_aligned(r, number_width(&parts, height), UI_RIGHT);
    r.w = rect_right(r) + LCD_WIDTH;    /* never cut short by rounding */
    r.y = bottom - height;
    r.h = height;

    bool mirrored = ui_mirror_pause();
    draw_parts(r, &parts, color);
    ui_mirror_resume(mirrored);
}
