/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The games' drawing calls on the plugin UI library. A game draws in the
 * puzzle's own pixels; board.puzzle says where those are on the screen and
 * board.area what may be drawn on. */
#include "touch.h"
#include "surface.h"
#include "lib/ui/ui_internal.h"

char status_text[80];

static struct rect clip_before; /* what was allowed before the game drew */
static struct rect cell;        /* the clip the game set; w = 0: none */
static struct rect changed;     /* to send to the LCD */
static bool happened;
static bool within_frame;       /* the library sends it to the LCD */

bool drawing_happened(void)
{
    bool had = happened;

    happened = false;
    return had;
}

static struct rect on_screen(int x, int y, int w, int h)
{
    return (struct rect){ board.puzzle.x + x, board.puzzle.y + y, w, h };
}

/* ---- the clip ---- */

static void whole_board(void)
{
    ui_clip_restore(clip_before);
    ui_clip(board.area);
    cell.w = 0;
}

static bool drawing_now;

bool is_drawing(void)
{
    return drawing_now;
}

static void start_drawing(drawing *dr)
{
    struct rect everywhere = { 0, 0, LCD_WIDTH, LCD_HEIGHT };

    (void)dr;
    happened = true;
    drawing_now = true;
    changed.w = 0;
    clip_before = ui_clip(everywhere);
    whole_board();
}

static void show_change(void)
{
    if (rect_is_empty(changed))
        return;
#ifdef PUZZLES_TOUCH
    if (ui_toast_ticks_left() > 0) {
        ui_redraw_rect(board.area);     /* the message goes on top again */
        return;
    }
#endif
    rb->lcd_update_rect(changed.x, changed.y, changed.w, changed.h);
}

static void end_drawing(drawing *dr)
{
    (void)dr;
    drawing_now = false;
    ui_clip_restore(clip_before);
    changed = rect_intersection(changed, board.area);
    if (!within_frame)
        show_change();
}

static void changed_part(drawing *dr, int x, int y, int w, int h)
{
    struct rect part = on_screen(x, y, w, h);

    (void)dr;
    changed = rect_is_empty(changed) ? part : rect_union(changed, part);
}

static void clip_to(drawing *dr, int x, int y, int w, int h)
{
    (void)dr;
    whole_board();
    cell = on_screen(x, y, w, h);
    ui_clip(cell);
}

static void no_clip(drawing *dr)
{
    (void)dr;
    whole_board();
}

/* ---- shapes ---- */

static void rectangle(drawing *dr, int x, int y, int w, int h, int color)
{
    (void)dr;
    surface_fill(on_screen(x, y, w, h), palette[color]);
}

/* A line that is neither level nor upright: a dot shared by two pixels for
 * each step along its longer direction */
static void slanting_line(int x0, int y0, int x1, int y1, ui_color color)
{
    int dx = x1 - x0, dy = y1 - y0;
    bool steep = abs(dy) > abs(dx);
    int steps = steep ? abs(dy) : abs(dx);

    for (int i = 0; i <= steps; i++) {
        /* 1/256 px across the line's direction */
        int across = (steep ? dx : dy) * i * 256 / steps;
        int whole = across >> 8, part = across & 0xff;

        if (steep) {
            int y = y0 + (dy > 0 ? i : -i);
            surface_dot(x0 + whole, y, color, 255 - part);
            surface_dot(x0 + whole + 1, y, color, part);
        } else {
            int x = x0 + (dx > 0 ? i : -i);
            surface_dot(x, y0 + whole, color, 255 - part);
            surface_dot(x, y0 + whole + 1, color, part);
        }
    }
}

static void line(drawing *dr, int x0, int y0, int x1, int y1, int color)
{
    struct rect box = on_screen(MIN(x0, x1), MIN(y0, y1),
                                abs(x1 - x0) + 1, abs(y1 - y0) + 1);

    (void)dr;
    if (x0 == x1 || y0 == y1)
        surface_fill(box, palette[color]);
    else if (ui_visible(rect_inset(box, -1, -1)))
        slanting_line(board.puzzle.x + x0, board.puzzle.y + y0,
                      board.puzzle.x + x1, board.puzzle.y + y1,
                      palette[color]);
}

/* The outline runs through the pixels at `radius`, and circles are centred
 * on a pixel */
static void circle(drawing *dr, int x, int y, int radius, int fill,
                   int outline)
{
    int center_x = UI_SUBPIXELS(board.puzzle.x + x) + 8;
    int center_y = UI_SUBPIXELS(board.puzzle.y + y) + 8;
    int outer = UI_SUBPIXELS(radius) + 8;
    struct rect box = on_screen(x - radius - 1, y - radius - 1,
                                2 * radius + 3, 2 * radius + 3);

    (void)dr;
    for (surface_open(box); surface_next(); ) {
        if (fill < 0) {
            ui_ring(board.puzzle.x + x, board.puzzle.y + y, radius, 1,
                    palette[outline]);
            continue;
        }
        ui_circle_sub(center_x, center_y, outer, palette[outline], 255);
        if (fill != outline)
            ui_circle_sub(center_x, center_y, outer - UI_SUBPIXELS(1),
                          palette[fill], 255);
    }
}

/* ---- text ---- */

/* A capital's height for a size of font. A digit alone has room for more
 * than a font would give it, and so have the sums in Keen's corners. */
static int capital_height(int font_size, const char *string)
{
    char last = string[0] ? string[strlen(string) - 1] : '0';
    bool is_sum = last < '0' || last > '9';

    if (font_size < 10 && string[0] && string[1] && is_sum)
        return font_size;
    return MAX(font_size * (string[1] ? 18 : 22) / 25, 5);
}

/* The largest text in a cell belongs in its middle. Some games, Solo for one,
 * put it a pixel or two beside that, which shows when cells are small. */
static void to_middle_of_cell(int *x, int *y, int font_size)
{
    int dx = cell.x + cell.w / 2 - *x;
    int dy = cell.y + cell.h / 2 - *y;

    if (cell.w > 0 && font_size * 2 >= cell.h && abs(dx) <= 2 && abs(dy) <= 2)
    {
        *x += dx;
        *y += dy;
    }
}

/* With room for the soft edges */
static struct rect text_box(int x, int y, int height, const char *string,
                            enum ui_align align)
{
    int width = lettering_width(height, string);

    if (align == UI_CENTER)
        x -= width / 2;
    else if (align == UI_RIGHT)
        x -= width;
    return (struct rect){ x - height / 4 - 1, y - 2, width + height / 2 + 2,
                          height + 5 };
}

static void text(drawing *dr, int x, int y, int font, int size, int align,
                 int color, const char *string)
{
    int height = capital_height(size, string);
    enum ui_align across = align & ALIGN_HCENTRE ? UI_CENTER
                         : align & ALIGN_HRIGHT ? UI_RIGHT : UI_LEFT;

    (void)dr;
    (void)font;
    x += board.puzzle.x;
    y += board.puzzle.y;
    if (across == UI_CENTER && align & ALIGN_VCENTRE)
        to_middle_of_cell(&x, &y, size);
    y -= align & ALIGN_VCENTRE ? height / 2 : height;
    for (surface_open(text_box(x, y, height, string, across));
         surface_next(); )
        lettering(x, y, height, string, palette[color], across);
}

static void status_bar_text(drawing *dr, const char *string)
{
    (void)dr;
    if (!strcmp(string, status_text))
        return;
    rb->strlcpy(status_text, string, sizeof(status_text));
    redraw_status();
}

/* ---- pieces of the screen, kept while something is carried over them ---- */

struct blitter {
    int w, h;
    struct rect kept;           /* on the screen; empty: nothing kept */
    int x, y;                   /* where, in the puzzle */
    fb_data *pixels;
};

static blitter *new_piece(drawing *dr, int w, int h)
{
    blitter *piece = snew(blitter);

    (void)dr;
    *piece = (blitter){ .w = w, .h = h, .pixels = snewn(w * h, fb_data) };
    return piece;
}

static void free_piece(drawing *dr, blitter *piece)
{
    (void)dr;
    sfree(piece->pixels);
    sfree(piece);
}

static void keep_piece(drawing *dr, blitter *piece, int x, int y)
{
    (void)dr;
    piece->x = x;
    piece->y = y;
    piece->kept = rect_intersection(on_screen(x, y, piece->w, piece->h),
                                    board.area);
    surface_read(piece->kept, piece->pixels, piece->w);
}

static void put_piece_back(drawing *dr, blitter *piece, int x, int y)
{
    struct rect r = rect_offset(piece->kept, x - piece->x, y - piece->y);

    (void)dr;
    surface_write(r, piece->pixels, piece->w);
}

const drawing_api screen_drawing = {
    .version = 1,
    .draw_text = text,
    .draw_rect = rectangle,
    .draw_line = line,
    .draw_polygon = draw_polygon_fallback,
    .draw_circle = circle,
    .draw_update = changed_part,
    .clip = clip_to,
    .unclip = no_clip,
    .start_draw = start_drawing,
    .end_draw = end_drawing,
    .status_bar = status_bar_text,
    .blitter_new = new_piece,
    .blitter_free = free_piece,
    .blitter_save = keep_piece,
    .blitter_load = put_piece_back,
};

#ifdef PUZZLES_TOUCH
/* ---- all of it, for the screen's draw() ---- */

static void draw_all(struct rect clip)
{
    struct rect before = ui_clip_get();

    ui_clip_restore(clip);
    surface_fill(board.area, palette[game_input()->background]);
    within_frame = true;
    midend_force_redraw(puzzle);
    within_frame = false;
    ui_clip_restore(before);
}

#ifdef HAVE_LCD_PALETTE
/* The games draw the whole puzzle or what changed, never a strip of it. So
 * it is drawn once, in the framebuffer, and each strip gets its part from
 * there. */
void draw_puzzle(void)
{
    static struct rect last;            /* the strip before */
    static long frame;
    struct rect strip = ui_clip_get();
    bool follows = frame == ui_now() && strip.y == rect_bottom(last) &&
                   strip.x == last.x && strip.w == last.w;

    if (!follows)
        draw_all((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT });
    last = strip;
    frame = ui_now();
    surface_show(board.area);
}
#else
void draw_puzzle(void)
{
    draw_all(ui_clip_get());
}
#endif
#endif /* PUZZLES_TOUCH */
