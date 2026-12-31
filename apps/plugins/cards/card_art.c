/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_art.h"
#include "card_shapes.h"
#include "card_pixels.h"

static struct { int width, height, radius, border; bool tiny; } size;
static bool four_colors;

/* ---- colours ---- */

/* The cards are paper in the light look and in the dark one; there it is a
 * little less bright */
static struct {
    ui_color face, edge, gold, skin, back, back_pattern, back_edge;
} paint;

static bool is_dark(ui_color color)
{
    return (color >> 16) + 2 * (color >> 8 & 0xff) + (color & 0xff) < 4 * 128;
}

static void share_colors(void);

void card_art_mix_colors(void)
{
    bool dark = is_dark(ui_colors.background);

    paint.face = dark ? 0xE9E3D6 : 0xFFFDF8;
    paint.edge = dark ? 0x8F897C : 0xA39C8E;
    paint.gold = 0xD8982A;
    paint.skin = 0xE9BE93;
    paint.back = dark ? 0x2F5D73 : 0x2F6B86;
    paint.back_pattern = dark ? 0x6C98A8 : 0x7FB0C2;
    paint.back_edge = ui_mix(paint.back, 0xFFFFFF, 45);
    share_colors();
}

static ui_color suit_color(int suit)
{
    static const ui_color colors[SUITS] = {
        [SPADES] = 0x20262E, [HEARTS] = 0xC5281F,
        [CLUBS] = 0x1E7A45, [DIAMONDS] = 0x1F62C4,
    };

    return colors[four_colors ? suit : suit & 1];
}

ui_color card_table_color(void)
{
    return ui_mix(ui_colors.background, ui_colors.positive, 20);
}

static ui_color slot_color(void)
{
    return ui_mix(card_table_color(), 0, 12);
}

static ui_color slot_line_color(void)
{
    return ui_mix(card_table_color(), ui_colors.text, 30);
}

/* Where the screen has few colours, it needs to know ours, the most important
 * first: the last are steps from the inks to the paper for soft edges */
static void share_colors(void)
{
#ifdef HAVE_LCD_PALETTE
    const int inks = four_colors ? SUITS : 2, steps = four_colors ? 1 : 2;
    const ui_color drawings[] = {
        paint.back, paint.gold, slot_line_color(), slot_color(),
        paint.back_pattern, paint.skin, paint.edge, paint.back_edge,
    };
    ui_color colors[2 + 2 * SUITS + ARRAYLEN(drawings)] = {
        card_table_color(), paint.face,
    };
    int count = 2;

    for (int suit = 0; suit < inks; suit++)
        colors[count++] = suit_color(suit);
    for (unsigned i = 0; i < ARRAYLEN(drawings); i++)
        colors[count++] = drawings[i];
    for (int i = 0; i < inks * steps; i++)
        colors[count++] = ui_mix(paint.face, suit_color(i % inks),
                                 100 * (i / inks + 1) / (steps + 1));
    ui_use_colors(colors, count);
#endif
}

void card_art_set_four_colors(bool on)
{
    four_colors = on;
    share_colors();
}

/* ---- the drawings in the size of the cards ---- */

struct stamp {
    int width, height;
    const struct shape *shape;          /* NULL: ready */
    struct shape_pixel *pixels;
};

static int pixels_used;

static struct stamp rank_stamps[RANKS], index_stamps[SUITS];
static struct stamp suit_stamps[SUITS], court_stamps[RANKS - JACK];

/* The pixels are worked out when the drawing is first needed */
static void plan_stamp(struct stamp *stamp, const struct shape *shape,
                       int height)
{
    stamp->width = shape_width(shape, height);
    stamp->height = height;
    stamp->shape = shape;
    stamp->pixels = card_art_pixels + pixels_used;
    if (pixels_used + stamp->width * height > card_art_pixels_count) {
        ui_log("no room for the drawings of cards %d wide", size.width);
        stamp->width = stamp->height = 0;
    }
    pixels_used += stamp->width * stamp->height;
}

static void plan_index_stamps(void)
{
    int rank_height = size.width * 38 / 100;

    for (int rank = 0; rank < RANKS; rank++)
        plan_stamp(&rank_stamps[rank], &rank_shapes[rank], rank_height);
    for (int suit = 0; suit < SUITS; suit++)
        plan_stamp(&index_stamps[suit], &suit_shapes[suit],
                   rank_height - 1);
}

void card_art_init(int width, int height)
{
    size.width = width;
    size.height = height;
    size.tiny = width < CARD_TINY;
    size.radius = size.tiny ? 2 : width / 9;
    size.border = size.tiny ? 1 : width / 14;
    card_art_mix_colors();

    pixels_used = 0;
    if (!size.tiny)
        plan_index_stamps();
    for (int suit = 0; suit < SUITS; suit++)
        plan_stamp(&suit_stamps[suit], &suit_shapes[suit],
                   size.tiny ? 11 : width * 58 / 100);
    for (int court = 0; court < RANKS - JACK; court++)
        plan_stamp(&court_stamps[court], &court_shapes[court],
                   size.tiny ? 13 : width * 76 / 100);
}

/* ---- on the screen ---- */

/* A card seen from the side: across, everything moves towards its middle */
struct view { int middle_x, percent; };

static int view_x(const struct view *view, int x)
{
    return view->middle_x + (x - view->middle_x) * view->percent / 100;
}

static ui_color shape_paint(int color, ui_color ink)
{
    return color == SHAPE_GOLD ? paint.gold
         : color == SHAPE_SKIN ? paint.skin
         : color == SHAPE_INK ? ink : paint.face;
}

static void draw_stamp_pixel(struct rect r, struct shape_pixel pixel,
                             ui_color ink)
{
    if (pixel.color == SHAPE_NONE && pixel.share == 15)
        return;
    ui_fill(r, ui_mix(shape_paint(pixel.under, ink),
                      shape_paint(pixel.color, ink), pixel.share * 100 / 15));
}

static void draw_stamp(struct stamp *stamp, int x, int y, ui_color ink,
                       const struct view *view)
{
    if (!ui_visible((struct rect){ x, y, stamp->width, stamp->height }))
        return;
    if (stamp->shape) {
        shape_rasterize(stamp->shape, stamp->height, stamp->pixels);
        stamp->shape = NULL;
    }

    for (int i = 0; i < stamp->width * stamp->height; i++) {
        int column = x + i % stamp->width;
        struct rect line = { x, y + i / stamp->width, stamp->width, 1 };

        if (column == x && !ui_visible(line)) {
            i += stamp->width - 1;
            continue;
        }
        int left = view_x(view, column);
        struct rect r = { left, y + i / stamp->width,
                          view_x(view, column + 1) - left, 1 };
        draw_stamp_pixel(r, stamp->pixels[i], ink);
    }
}

/* Hand-set pixels; `rows` is one string, a line after the other */
static void draw_glyph(const struct pixel_glyph *glyph, int x, int y,
                       ui_color ink, const struct view *view)
{
    for (int i = 0; glyph->rows[i]; i++) {
        int column = x + i % glyph->width;
        int left = view_x(view, column);
        if (glyph->rows[i] == '#')
            ui_fill((struct rect){ left, y + i / glyph->width,
                                   view_x(view, column + 1) - left, 1 }, ink);
    }
}

/* ---- the face ---- */

int card_index_height(void)
{
    return size.tiny ? 10 : rank_stamps[ACE].height + 2 * size.border;
}

int card_index_width(void)
{
    return size.tiny ? size.width
                     : rank_stamps[QUEEN].width + index_stamps[0].width +
                       2 * size.border;
}

static void draw_index(int x, int y, card_t card, ui_color ink,
                       const struct view *view)
{
    int rank = card_rank(card), suit = card_suit(card);

    x += size.border + 1;
    y += size.border + 1;
    if (size.tiny) {
        /* the "10" takes the pixel that the others leave free at each side */
        int free = rank == TEN ? 0 : 1;
        x += free - 1;
        draw_glyph(&rank_pixels[rank], x, y, ink, view);
        draw_glyph(&suit_pixels[suit], x + size.width - 2 - 2 * free - 7, y,
                   ink, view);
        return;
    }
    draw_stamp(&rank_stamps[rank], x, y, ink, view);
    draw_stamp(&index_stamps[suit],
               x + rank_stamps[rank].width + 1 + size.width / 28, y, ink,
               view);
}

/* The big suit in the middle of what the index leaves, or a figure standing
 * on the edge */
static void draw_picture(int x, int y, card_t card, ui_color ink,
                         const struct view *view)
{
    int rank = card_rank(card), top = card_index_height();
    struct stamp *stamp = rank >= JACK ? &court_stamps[rank - JACK]
                                       : &suit_stamps[card_suit(card)];
    int room = size.height - top - 1 - stamp->height;

    draw_stamp(stamp, x + (size.width - stamp->width + 1) / 2,
               y + top + (rank >= JACK ? room : room / 2), ink, view);
}

/* ---- the back: a net of diamonds in a frame ---- */

/* `across` and `down` from the middle of the card */
static bool in_back_pattern(int across, int down, int spacing)
{
    int rising = (across + down + 64 * spacing) % spacing;
    int falling = (across - down + 64 * spacing) % spacing;

    return rising == 0 || falling == 0 ||
           (rising == spacing / 2 && falling == spacing / 2);
}

static void draw_back_pattern(struct rect r, const struct view *view)
{
    struct rect net = rect_inset(r, size.tiny ? 2 : 3, size.tiny ? 2 : 3);
    int spacing = size.tiny ? 6 : size.width / 15 * 4;

    for (int i = 0; i < net.w * net.h; i++) {
        int column = i % net.w, row = i / net.w;
        int left = view_x(view, net.x + column);

        if (column == 0 &&
            !ui_visible((struct rect){ net.x, net.y + row, net.w, 1 })) {
            i += net.w - 1;
            continue;
        }
        if (in_back_pattern(column - net.w / 2, row - net.h / 2, spacing))
            ui_fill((struct rect){ left, net.y + row,
                                   view_x(view, net.x + column + 1) - left,
                                   1 }, paint.back_pattern);
    }
}

/* ---- cards ---- */

void card_draw(int x, int y, card_t card, bool face_up, int width_percent)
{
    struct rect whole = { x, y, size.width, size.height };
    struct view view = { x + size.width / 2, width_percent };
    int left = view_x(&view, x), right = view_x(&view, x + size.width);
    struct rect seen = { left, y, MAX(right - left, 1), size.height };

    if (!ui_visible(whole))
        return;
    ui_fill_round(seen, size.radius, face_up ? paint.face : paint.back);
    if (face_up) {
        ui_color ink = suit_color(card_suit(card));
        draw_index(x, y, card, ink, &view);
        draw_picture(x, y, card, ink, &view);
    } else
        draw_back_pattern(whole, &view);
    ui_outline_round(seen, size.radius, 1,
                     face_up ? paint.edge : paint.back_edge);
}

void card_draw_slot(int x, int y, int suit)
{
    struct rect r = { x, y, size.width, size.height };
    ui_color line = slot_line_color();
    struct view view = { x + size.width / 2, 100 };

    if (!ui_visible(r))
        return;
    ui_fill_round(r, size.radius, slot_color());
    ui_outline_round(r, size.radius, 1, line);
    if (suit >= 0) {
        struct stamp *stamp = &suit_stamps[suit];
        ui_color face = paint.face;

        /* the edges of the drawing blend into the slot, not into paper */
        paint.face = slot_color();
        draw_stamp(stamp, x + (size.width - stamp->width + 1) / 2,
                   y + (size.height - stamp->height) / 2, line, &view);
        paint.face = face;
    }
}

void card_draw_frame(struct rect r, ui_color color)
{
    ui_outline_round(rect_inset(r, -1, -1), size.radius + 1,
                     size.tiny ? 2 : 3, color);
}

/* The suits by their letters: no voice file has their names, and spelled out
 * they take too long */
void card_add_words(char *text, size_t size, card_t card)
{
    static const char *const names[RANKS] = {
        "A", "2", "3", "4", "5", "6", "7", "8", "9", "10",
        "J", "Queen", "King",
    };
    static const char *const suits[SUITS] = { " S", " H", " C", " D" };

    rb->strlcat(text, names[card_rank(card)], size);
    rb->strlcat(text, suits[card_suit(card)], size);
}
