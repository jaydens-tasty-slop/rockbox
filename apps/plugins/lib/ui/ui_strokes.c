/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Drawings made of thick lines with round ends: lines, icons and the large
 * numerals. All strokes of a drawing are covered in one pass, so where they
 * cross or meet nothing shows. */
#include "ui_internal.h"
#include "fixedpoint.h"

#define MAX_LINES 72

struct line { short x0, y0, x1, y1; };          /* 1/16 px */

/* ---- covering pixels ---- */

/* The lines of the drawing being made, with what is needed to find their
 * distance from a pixel quickly. Static, not on the main thread's small
 * stack. */
static struct prepared_line {
    struct line line;
    int length_squared;
    short dx, dy, length;
    short left, right, top, bottom;             /* what it can touch */
} prepared[MAX_LINES];

void *ui_scratch(size_t *size)
{
#ifdef SIMULATOR
    /* on a PC pointers are twice as large: as many have to fit */
    static long long buffer[2 * sizeof(prepared) / sizeof(long long)];
#else
    struct prepared_line *const buffer = prepared;
#endif

    *size = MAX(sizeof(prepared), sizeof(buffer));
    return buffer;
}

static void prepare_line(struct prepared_line *p, int reach)
{
    const struct line *line = &p->line;

    p->dx = line->x1 - line->x0;
    p->dy = line->y1 - line->y0;
    p->length_squared = p->dx * p->dx + p->dy * p->dy;
    p->length = ui_square_root(p->length_squared);
    p->left = MIN(line->x0, line->x1) - reach;
    p->right = MAX(line->x0, line->x1) + reach;
    p->top = MIN(line->y0, line->y1) - reach;
    p->bottom = MAX(line->y0, line->y1) + reach;
}

static int distance_squared(const struct prepared_line *p, int x, int y)
{
    int from_start_x = x - p->line.x0, from_start_y = y - p->line.y0;
    int along = from_start_x * p->dx + from_start_y * p->dy;

    if (along <= 0)                             /* nearest is the start */
        return from_start_x * from_start_x + from_start_y * from_start_y;
    if (along >= p->length_squared) {           /* ... the end */
        int from_end_x = x - p->line.x1, from_end_y = y - p->line.y1;
        return from_end_x * from_end_x + from_end_y * from_end_y;
    }
    int beside = abs(from_start_x * p->dy - from_start_y * p->dx) / p->length;
    return beside * beside;
}

/* The lines that can touch a row of pixels, so that each pixel looks at only
 * the few that are near it */
static int lines_on_row(int count, int y, unsigned char *on_row)
{
    int found = 0;

    for (int i = 0; i < count; i++)
        if (y >= prepared[i].top && y <= prepared[i].bottom)
            on_row[found++] = i;
    return found;
}

static int nearest_squared(const unsigned char *on_row, int count,
                           int x, int y)
{
    int nearest = INT_MAX;

    for (int i = 0; i < count; i++) {
        const struct prepared_line *p = &prepared[on_row[i]];
        if (x >= p->left && x <= p->right)
            nearest = MIN(nearest, distance_squared(p, x, y));
    }
    return nearest;
}

/* A row that only one line can touch. Where nearest_squared() would divide,
 * the products are compared instead, with the same result. */
static void draw_line_on_row(const struct prepared_line *p, int y, int left,
                             int right, int half, ui_color color, int opacity)
{
    int inside = MAX(half - 8, 0), reach = half + 8;
    int from_x = PIXEL_CENTER(left) - p->line.x0;
    int from_y = PIXEL_CENTER(y) - p->line.y0;
    int along = from_x * p->dx + from_y * p->dy;
    int across = from_x * p->dy - from_y * p->dx;
    int far = (reach + 1) * (p->length + 1), step = 16 * p->dy;
    int run = 0;                        /* pixels well inside, up to x */
    int x = left;

    for (; x < right; x++, along += 16 * p->dx, across += step) {
        if (abs(across) >= far) {
            if (step == 0 || (across > 0) == (step > 0))
                break;                  /* and ever farther */
            int skipped = (abs(across) - far) / abs(step);
            x += skipped;
            along += skipped * 16 * p->dx;
            across += skipped * step;
            if (x >= right)
                break;
        }
        bool beside = along > 0 && along < p->length_squared;
        int squared;

        if (beside && abs(across) < (inside + 1) * p->length)
            squared = 0;
        else if (beside && abs(across) >= reach * p->length)
            squared = INT_MAX;
        else
            squared = distance_squared(p, PIXEL_CENTER(x), PIXEL_CENTER(y));
        if (squared <= inside * inside) {
            run++;
            continue;
        }
        if (run)
            ui_fill_alpha((struct rect){ x - run, y, run, 1 }, color,
                          opacity);
        run = 0;
        if (squared < reach * reach)
            ui_cover_pixel(x, y, ui_square_root(squared) - half, color,
                           opacity);
    }
    ui_fill_alpha((struct rect){ x - run, y, run, 1 }, color, opacity);
}

/* The first `count` of prepared[], whose ends are set */
static void draw_lines(int count, int thickness, ui_color color, int opacity)
{
    unsigned char on_row[MAX_LINES];
    int half = thickness / 2, reach = half + 8;
    int inside = MAX(half - 8, 0);
    int left = INT_MAX, right = INT_MIN, top = INT_MAX, bottom = INT_MIN;

    for (int i = 0; i < count; i++) {
        prepare_line(&prepared[i], reach);
        left = MIN(left, prepared[i].left);
        right = MAX(right, prepared[i].right);
        top = MIN(top, prepared[i].top);
        bottom = MAX(bottom, prepared[i].bottom);
    }
    if (count == 0)
        return;

    struct rect bounds = { left / 16 - 1, top / 16 - 1,
                           (right - left) / 16 + 3, (bottom - top) / 16 + 3 };
    struct rect seen = rect_intersection(bounds, ui_clip_get());

    ui_list_note_drawing((struct rect){ bounds.x + 1, bounds.y + 1,
                                        bounds.w - 2, bounds.h - 2 });
    for (int y = seen.y; y < rect_bottom(seen); y++) {
        int row_count = lines_on_row(count, PIXEL_CENTER(y), on_row);

        if (row_count == 1) {
            draw_line_on_row(&prepared[on_row[0]], y, seen.x,
                             rect_right(seen), half, color, opacity);
            continue;
        }
        for (int x = seen.x; row_count && x < rect_right(seen); x++) {
            int squared = nearest_squared(on_row, row_count, PIXEL_CENTER(x),
                                          PIXEL_CENTER(y));
            /* the square root only on the edge */
            if (squared <= inside * inside)
                ui_blend_pixel(x, y, color, opacity);
            else if (squared < reach * reach)
                ui_cover_pixel(x, y, ui_square_root(squared) - half, color,
                               opacity);
        }
    }
}

void ui_line_sub(int x0, int y0, int x1, int y1, int thickness,
                 ui_color color, int opacity)
{
    prepared[0].line = (struct line){ x0, y0, x1, y1 };
    draw_lines(1, thickness, color, opacity);
}

void ui_line(int x0, int y0, int x1, int y1, int thickness, ui_color color)
{
    /* through the pixels' centres */
    ui_line_sub(PIXEL_CENTER(x0), PIXEL_CENTER(y0), PIXEL_CENTER(x1),
                PIXEL_CENTER(y1), UI_SUBPIXELS(thickness), color, 255);
}

/* ---- drawings: lines and arcs in a box of their own units ---- */

enum part_kind { PART_LINE, PART_LINE_ON, PART_ARC };

/* LINE from a point to another; LINE_ON from where the last part ended; ARC
 * of an ellipse about a centre, clockwise in degrees from 3 o'clock */
struct part { unsigned char kind; unsigned char x, y, x1, y1; short from, to; };

#define LINE(x0, y0, x1, y1)     { PART_LINE, x0, y0, x1, y1, 0, 0 }
#define LINE_ON(x, y)            { PART_LINE_ON, x, y, 0, 0, 0, 0 }
#define ARC(cx, cy, rx, ry, from, to) { PART_ARC, cx, cy, rx, ry, from, to }
#define DOT(x, y)                LINE(x, y, x, y)

struct drawing { const struct part *parts; int count; };
#define DRAWING(parts)  { parts, ARRAYLEN(parts) }

/* Where a drawing's box goes on the screen, 1/16 px */
struct placement {
    int x, y, w, h;             /* the box */
    int units_w, units_h;       /* its size in the drawing's units */
};

/* A drawing's lines are built up in prepared[]; unit coordinates are times
 * 16 */
static struct {
    int count;
    int pen_x, pen_y;           /* where the last part ended */
} outline;

static int place_x(const struct placement *place, int x)
{
    return place->x + x * place->w / (place->units_w * 16);
}

static int place_y(const struct placement *place, int y)
{
    return place->y + y * place->h / (place->units_h * 16);
}

static void outline_line_to(const struct placement *place, int x, int y)
{
    if (outline.count < MAX_LINES)
        prepared[outline.count++].line = (struct line){
            place_x(place, outline.pen_x), place_y(place, outline.pen_y),
            place_x(place, x), place_y(place, y),
        };
    outline.pen_x = x;
    outline.pen_y = y;
}

/* Lines for a quarter of an arc: as many as keep them within 1/10 px of it.
 * Each costs time, and MAX_LINES is all that a drawing has */
static int lines_a_quarter(const struct placement *place,
                           const struct part *arc)
{
    int radius = MAX(arc->x1 * place->w / place->units_w,
                     arc->y1 * place->h / place->units_h) / 16;

    return radius < 3 ? 3 : radius < 6 ? 5 : radius < 12 ? 6 : 8;
}

static void outline_arc(const struct placement *place, const struct part *arc)
{
    int degrees = arc->to - arc->from;
    int steps = (degrees * lines_a_quarter(place, arc) + 89) / 90;

    for (int i = 0; i <= steps; i++) {
        int angle = (arc->from + degrees * i / steps) % 360;
        int x = arc->x * 16 + arc->x1 * fp14_cos(angle) / 1024;
        int y = arc->y * 16 + arc->y1 * fp14_sin(angle) / 1024;

        if (i == 0) {
            outline.pen_x = x;
            outline.pen_y = y;
        } else
            outline_line_to(place, x, y);
    }
}

static void draw_drawing(const struct drawing *drawing,
                         const struct placement *place, int thickness,
                         ui_color color)
{
    outline.count = 0;
    for (int i = 0; i < drawing->count; i++) {
        const struct part *part = &drawing->parts[i];

        switch (part->kind) {
        case PART_LINE:
            outline.pen_x = part->x * 16;
            outline.pen_y = part->y * 16;
            outline_line_to(place, part->x1 * 16, part->y1 * 16);
            break;
        case PART_LINE_ON:
            outline_line_to(place, part->x * 16, part->y * 16);
            break;
        case PART_ARC:
            outline_arc(place, part);
            break;
        }
    }
    draw_lines(outline.count, thickness, color, 255);
}

/* ---- numerals, in a box 100 wide and 160 high ---- */

#define DIGIT_UNITS_W 100
#define DIGIT_UNITS_H 160

static const struct part digit_0[] = {
    LINE(0, 50, 0, 110), LINE(100, 50, 100, 110),
    ARC(50, 50, 50, 50, 180, 360), ARC(50, 110, 50, 50, 0, 180),
};
static const struct part digit_1[] = {
    LINE(60, 0, 60, 160), LINE(60, 0, 22, 30),
};
static const struct part digit_2[] = {
    ARC(50, 48, 50, 48, 190, 380), LINE_ON(0, 160), LINE_ON(100, 160),
};
static const struct part digit_3[] = {
    ARC(50, 40, 46, 40, 200, 450), ARC(50, 120, 50, 40, 270, 520),
};
static const struct part digit_4[] = {
    LINE(70, 160, 70, 0), LINE_ON(0, 110), LINE_ON(100, 110),
};
static const struct part digit_5[] = {
    LINE(95, 0, 10, 0), LINE_ON(18, 70), ARC(50, 110, 50, 50, 235, 520),
};
static const struct part digit_6[] = {          /* the stem is a tangent */
    ARC(50, 110, 50, 50, 0, 360), LINE(10, 81, 68, 0),
};
static const struct part digit_7[] = {
    LINE(0, 0, 100, 0), LINE_ON(36, 160),
};
static const struct part digit_8[] = {          /* the loops touch at 74 */
    ARC(50, 37, 42, 37, 0, 360), ARC(50, 117, 50, 43, 0, 360),
};
static const struct part digit_9[] = {
    ARC(50, 50, 50, 50, 0, 360), LINE(90, 79, 32, 160),
};
static const struct part digit_minus[] = { LINE(8, 80, 92, 80) };
static const struct part digit_plus[] = {
    LINE(50, 34, 50, 126), LINE(8, 80, 92, 80),
};
static const struct part digit_slash[] = { LINE(88, 0, 12, 160) };
static const struct part digit_percent[] = {
    LINE(92, 0, 8, 160), ARC(18, 32, 18, 26, 0, 360),
    ARC(82, 128, 18, 26, 0, 360),
};
static const struct part digit_colon[] = { DOT(50, 52), DOT(50, 118) };
static const struct part digit_point[] = { DOT(50, 160) };
static const struct part digit_comma[] = { LINE(58, 150, 36, 186) };

static const struct digit { char character; struct drawing drawing; }
digits_drawn[] = {
    { '0', DRAWING(digit_0) }, { '1', DRAWING(digit_1) },
    { '2', DRAWING(digit_2) }, { '3', DRAWING(digit_3) },
    { '4', DRAWING(digit_4) }, { '5', DRAWING(digit_5) },
    { '6', DRAWING(digit_6) }, { '7', DRAWING(digit_7) },
    { '8', DRAWING(digit_8) }, { '9', DRAWING(digit_9) },
    { '-', DRAWING(digit_minus) }, { '+', DRAWING(digit_plus) },
    { '/', DRAWING(digit_slash) }, { '%', DRAWING(digit_percent) },
    { ':', DRAWING(digit_colon) }, { '.', DRAWING(digit_point) },
    { ',', DRAWING(digit_comma) },
};

static const struct drawing *digit_drawing(char character)
{
    for (unsigned i = 0; i < ARRAYLEN(digits_drawn); i++)
        if (digits_drawn[i].character == character)
            return &digits_drawn[i].drawing;
    return NULL;
}

static bool is_narrow(char character)
{
    return character == ':' || character == '.' || character == ',' ||
           character == ' ';
}

/* How far the next character is, and the gap that is part of it */
static int digit_advance(int height, char character)
{
    return height * (is_narrow(character) ? 22 : 68) / 100;
}

static int digit_gap(int height, char character)
{
    return is_narrow(character) ? 0 : height * 12 / 100;
}

/* Large numerals are lighter for their height than small ones; 1/16 px */
static int digit_thickness(int height)
{
    int permille = ui_clamp(140 - height, 75, 130);
    return MAX(24, UI_SUBPIXELS(height) * permille / 1000);
}

int ui_digits_width(int height, const char *digits)
{
    int width = 0;

    for (const char *c = digits; *c; c++)
        width += digit_advance(height, *c) - (c[1] ? 0 : digit_gap(height, *c));
    return width;
}

int ui_digits_fit(int width, int max_height, const char *digits)
{
    int height = max_height;

    /* the width grows evenly with the height, but for rounding */
    int needed = ui_digits_width(max_height, digits);
    if (needed > width)
        height = max_height * width / needed;
    while (height > 6 && ui_digits_width(height, digits) > width)
        height--;
    return height;
}

/* Where digits begin in r */
static int digits_start(struct rect r, const char *digits,
                        enum ui_align align)
{
    return ui_aligned(r, ui_digits_width(r.h, digits), align);
}

void ui_redraw_digits(struct rect r, const char *before, const char *after,
                      enum ui_align align)
{
    int start_before = digits_start(r, before, align);
    int start = digits_start(r, after, align);
    int end = MAX(start_before + ui_digits_width(r.h, before),
                  start + ui_digits_width(r.h, after));

    if (!rb->strcmp(before, after))
        return;
    if (start == start_before)
        /* the same up to the first that differs */
        while (*before && *before == *after) {
            start += digit_advance(r.h, *after);
            before++;
            after++;
        }
    else
        start = MIN(start, start_before);
    ui_redraw_rect((struct rect){ start - 2, r.y - 2, end - start + 4,
                                  r.h * 5 / 4 + 4 });
}

void ui_digits(struct rect r, const char *digits, ui_color color,
               enum ui_align align)
{
    int height = r.h, thickness = digit_thickness(height);
    int x = digits_start(r, digits, align);

    if (UI_SPEECH && ui_speech_text(r, digits))
        return;
    for (const char *c = digits; *c; c++) {
        int advance = digit_advance(height, *c);
        int box_w = advance - digit_gap(height, *c);
        const struct drawing *drawing = digit_drawing(*c);
        struct rect touched = { x - 2, r.y - 2, advance + 4,
                                height * 5 / 4 + 4 };

        if (drawing && ui_visible(touched)) {
            struct placement place = {
                /* the strokes' outer edges fill the box */
                .x = UI_SUBPIXELS(x) + thickness / 2,
                .y = UI_SUBPIXELS(r.y) + thickness / 2,
                .w = MAX(UI_SUBPIXELS(box_w) - thickness, 0),
                .h = UI_SUBPIXELS(height) - thickness,
                .units_w = DIGIT_UNITS_W, .units_h = DIGIT_UNITS_H,
            };
            draw_drawing(drawing, &place,
                         is_narrow(*c) ? thickness * 7 / 5 : thickness, color);
        }
        x += advance;
    }
}

/* ---- icons, in a box of 100 x 100 ---- */

static const struct part icon_back[] = { LINE(62, 20, 32, 50), LINE_ON(62, 80) };
static const struct part icon_forward[] = { LINE(38, 20, 68, 50), LINE_ON(38, 80) };
static const struct part icon_up[] = { LINE(20, 64, 50, 34), LINE_ON(80, 64) };
static const struct part icon_down[] = { LINE(20, 36, 50, 66), LINE_ON(80, 36) };
static const struct part icon_more[] = { DOT(20, 50), DOT(50, 50), DOT(80, 50) };
static const struct part icon_plus[] = {
    LINE(50, 20, 50, 80), LINE(20, 50, 80, 50),
};
static const struct part icon_minus[] = { LINE(20, 50, 80, 50) };
static const struct part icon_close[] = {
    LINE(26, 26, 74, 74), LINE(74, 26, 26, 74),
};
static const struct part icon_check[] = { LINE(18, 54, 40, 76), LINE_ON(82, 28) };
static const struct part icon_play[] = {
    LINE(34, 22, 34, 78), LINE_ON(76, 50), LINE_ON(34, 22),
};
static const struct part icon_pause[] = {
    LINE(36, 24, 36, 76), LINE(64, 24, 64, 76),
};
static const struct part icon_stop[] = {
    LINE(26, 26, 74, 26), LINE_ON(74, 74), LINE_ON(26, 74), LINE_ON(26, 26),
};
static const struct part icon_record[] = {
    ARC(50, 50, 30, 30, 0, 360), ARC(50, 50, 16, 16, 0, 360),
    ARC(50, 50, 5, 5, 0, 360),
};
static const struct part icon_previous[] = {
    LINE(28, 24, 28, 76), LINE(72, 24, 72, 76), LINE_ON(36, 50),
    LINE_ON(72, 24),
};
static const struct part icon_next[] = {
    LINE(72, 24, 72, 76), LINE(28, 24, 28, 76), LINE_ON(64, 50),
    LINE_ON(28, 24),
};
static const struct part icon_search[] = {
    ARC(43, 43, 27, 27, 0, 360), LINE(63, 63, 84, 84),
};
static const struct part icon_trash[] = {
    LINE(16, 28, 84, 28), LINE(38, 14, 62, 14), LINE(26, 28, 32, 86),
    LINE_ON(68, 86), LINE_ON(74, 28), LINE(50, 44, 50, 70),
};
static const struct part icon_edit[] = {
    LINE(16, 84, 22, 62), LINE_ON(68, 16), LINE_ON(84, 32), LINE_ON(38, 78),
    LINE_ON(16, 84),
};
static const struct part icon_undo[] = {
    LINE(34, 14, 16, 34), LINE_ON(36, 52), LINE(16, 34, 58, 34),
    ARC(58, 58, 26, 24, 270, 450), LINE_ON(34, 82),
};
static const struct part icon_settings[] = {
    LINE(14, 30, 86, 30), LINE(14, 70, 86, 70), ARC(64, 30, 9, 9, 0, 360),
    ARC(36, 70, 9, 9, 0, 360),
};
static const struct part icon_folder[] = {
    LINE(12, 80, 12, 22), LINE_ON(40, 22), LINE_ON(50, 34), LINE_ON(88, 34),
    LINE_ON(88, 80), LINE_ON(12, 80),
};
static const struct part icon_file[] = {
    LINE(24, 12, 58, 12), LINE_ON(78, 32), LINE_ON(78, 88), LINE_ON(24, 88),
    LINE_ON(24, 12), LINE(38, 52, 64, 52), LINE(38, 70, 64, 70),
};
static const struct part icon_bookmark[] = {
    LINE(28, 14, 72, 14), LINE_ON(72, 86), LINE_ON(50, 66), LINE_ON(28, 86),
    LINE_ON(28, 14),
};
static const struct part icon_star[] = {
    LINE(50, 12, 61, 38), LINE_ON(90, 41), LINE_ON(68, 60), LINE_ON(75, 88),
    LINE_ON(50, 72), LINE_ON(25, 88), LINE_ON(32, 60), LINE_ON(10, 41),
    LINE_ON(39, 38), LINE_ON(50, 12),
};
static const struct part icon_lock[] = {
    LINE(22, 46, 78, 46), LINE_ON(78, 86), LINE_ON(22, 86), LINE_ON(22, 46),
    ARC(50, 34, 18, 20, 180, 360), LINE(32, 34, 32, 46), LINE(68, 34, 68, 46),
};
static const struct part icon_bell[] = {
    ARC(50, 52, 32, 32, 180, 360), LINE(18, 52, 14, 74), LINE(82, 52, 86, 74),
    LINE(8, 76, 92, 76), DOT(50, 90), DOT(50, 14),
};
static const struct part icon_clock[] = {
    ARC(50, 50, 38, 38, 0, 360), LINE(50, 28, 50, 50), LINE_ON(66, 60),
};
static const struct part icon_note[] = {
    ARC(32, 76, 12, 10, 0, 360), ARC(74, 68, 12, 10, 0, 360),
    LINE(44, 76, 44, 22), LINE_ON(86, 14), LINE_ON(86, 68),
};
static const struct part icon_light[] = {
    ARC(50, 50, 16, 16, 0, 360), LINE(50, 10, 50, 18), LINE(50, 82, 50, 90),
    LINE(10, 50, 18, 50), LINE(82, 50, 90, 50), LINE(22, 22, 27, 27),
    LINE(73, 73, 78, 78), LINE(22, 78, 27, 73), LINE(73, 27, 78, 22),
};

static const struct part icon_bluetooth[] = {
    LINE(26, 30, 74, 70), LINE_ON(50, 92), LINE_ON(50, 8), LINE_ON(74, 30),
    LINE_ON(26, 70),
};

static const struct drawing icons[UI_ICON_COUNT] = {
    [UI_ICON_BACK] = DRAWING(icon_back),
    [UI_ICON_FORWARD] = DRAWING(icon_forward),
    [UI_ICON_UP] = DRAWING(icon_up),
    [UI_ICON_DOWN] = DRAWING(icon_down),
    [UI_ICON_MORE] = DRAWING(icon_more),
    [UI_ICON_PLUS] = DRAWING(icon_plus),
    [UI_ICON_MINUS] = DRAWING(icon_minus),
    [UI_ICON_CLOSE] = DRAWING(icon_close),
    [UI_ICON_CHECK] = DRAWING(icon_check),
    [UI_ICON_PLAY] = DRAWING(icon_play),
    [UI_ICON_PAUSE] = DRAWING(icon_pause),
    [UI_ICON_STOP] = DRAWING(icon_stop),
    [UI_ICON_RECORD] = DRAWING(icon_record),
    [UI_ICON_PREVIOUS] = DRAWING(icon_previous),
    [UI_ICON_NEXT] = DRAWING(icon_next),
    [UI_ICON_SEARCH] = DRAWING(icon_search),
    [UI_ICON_TRASH] = DRAWING(icon_trash),
    [UI_ICON_EDIT] = DRAWING(icon_edit),
    [UI_ICON_UNDO] = DRAWING(icon_undo),
    [UI_ICON_SETTINGS] = DRAWING(icon_settings),
    [UI_ICON_FOLDER] = DRAWING(icon_folder),
    [UI_ICON_FILE] = DRAWING(icon_file),
    [UI_ICON_BOOKMARK] = DRAWING(icon_bookmark),
    [UI_ICON_STAR] = DRAWING(icon_star),
    [UI_ICON_LOCK] = DRAWING(icon_lock),
    [UI_ICON_BELL] = DRAWING(icon_bell),
    [UI_ICON_CLOCK] = DRAWING(icon_clock),
    [UI_ICON_NOTE] = DRAWING(icon_note),
    [UI_ICON_LIGHT] = DRAWING(icon_light),
    [UI_ICON_BLUETOOTH] = DRAWING(icon_bluetooth),
};

/* The largest square in the middle of r, as a box of 100 x 100 */
static struct placement place_in_square(struct rect r)
{
    int size = MIN(r.w, r.h);
    struct rect square = rect_centered(r, size, size);

    return (struct placement){
        .x = UI_SUBPIXELS(square.x), .y = UI_SUBPIXELS(square.y),
        .w = UI_SUBPIXELS(size), .h = UI_SUBPIXELS(size),
        .units_w = 100, .units_h = 100,
    };
}

/* An arrow points where one goes; Previous and Next on a tape don't turn */
static enum ui_icon turned_icon(enum ui_icon icon)
{
    if (ui_mirrored && icon == UI_ICON_BACK)
        return UI_ICON_FORWARD;
    if (ui_mirrored && icon == UI_ICON_FORWARD)
        return UI_ICON_BACK;
    return icon;
}

void ui_icon(struct rect r, enum ui_icon icon, ui_color color)
{
    struct placement place = place_in_square(r);

    if (UI_SPEECH && icon != UI_ICON_NONE)
        ui_speech_icon(r, icon);
    if (icon != UI_ICON_NONE && ui_visible(r))
        draw_drawing(&icons[turned_icon(icon)], &place,
                     MAX(24, place.w * 11 / 100), color);
}

void ui_strokes(struct rect r, const struct ui_stroke *strokes, int count,
                int thickness, ui_color color)
{
    struct placement place = place_in_square(r);

    if (!ui_visible(r))
        return;
    outline.count = 0;
    for (int i = 0; i < count; i++) {
        outline.pen_x = strokes[i].x0 * 16;
        outline.pen_y = strokes[i].y0 * 16;
        outline_line_to(&place, strokes[i].x1 * 16, strokes[i].y1 * 16);
    }
    draw_lines(outline.count, UI_SUBPIXELS(thickness), color, 255);
}
