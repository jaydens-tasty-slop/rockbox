/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_table.h"

#define SLIDE_TICKS     (HZ / 4)
#define SHAKE_TICKS     (HZ / 5)
#define SHAKE_PIXELS    (UI_SMALL ? 3 : 6)
#define SHADOW          (UI_SMALL ? 1 : 3)
#define SHADOW_OPACITY  70

struct spot { short x, y; bool face_up; };

struct piece {
    bool on_table, picked;
    card_t card;
    struct spot home, start;
    short delay;                        /* ticks before it sets off */
    struct ui_anim slide;               /* 0..1000 of the way */
};

static struct piece pieces[PIECES_MAX];
/* Pieces from the back to the front, now and before the last change */
static short put_order[PIECES_MAX], order_before[PIECES_MAX];
static int put_count, count_before;
static int card_width, card_height;
static int lift_x, lift_y;

void card_table_init(int width, int height)
{
    memset(pieces, 0, sizeof(pieces));
    put_count = 0;
    lift_x = lift_y = 0;
    card_width = width;
    card_height = height;
    card_art_init(width, height);
}

/* ---- where a card is seen ---- */

static bool is_moving(const struct piece *piece)
{
    return ui_now() - piece->slide.start_tick <
           piece->delay + piece->slide.duration;
}

static bool is_waiting(const struct piece *piece)
{
    return is_moving(piece) &&
           ui_now() - piece->slide.start_tick < piece->delay;
}

/* 0..1000 of the way home */
static int progress(const struct piece *piece)
{
    struct ui_anim slide = piece->slide;

    if (is_waiting(piece))
        return 0;
    slide.start_tick += piece->delay;
    return ui_anim_value(&slide);
}

static struct spot seen_spot(const struct piece *piece)
{
    int way = progress(piece);
    struct spot spot = piece->home;

    if (is_moving(piece)) {
        const struct spot *start = &piece->start;
        spot.x = start->x + (spot.x - start->x) * way / 1000;
        spot.y = start->y + (spot.y - start->y) * way / 1000;
        if (way < 500)
            spot.face_up = start->face_up;
    }
    if (piece->picked) {
        spot.x += lift_x;
        spot.y += lift_y;
    }
    return spot;
}

static struct rect card_rect(int x, int y)
{
    return (struct rect){ x, y, card_width, card_height };
}

/* With the shadow of a card above the table */
static struct rect with_shadow(struct rect r)
{
    r.w += SHADOW;
    r.h += SHADOW;
    return r;
}

struct rect card_table_card_size(void)
{
    return card_rect(0, 0);
}

struct rect card_table_seen(int piece)
{
    struct spot spot = seen_spot(&pieces[piece]);

    return card_rect(spot.x, spot.y);
}

bool card_table_is_moving(void)
{
    for (int i = 0; i < put_count; i++)
        if (is_moving(&pieces[put_order[i]]))
            return true;
    return false;
}

bool card_table_has_arrived(int piece)
{
    return pieces[piece].on_table && !is_moving(&pieces[piece]);
}

void card_table_arrive(void)
{
    for (int i = 0; i < PIECES_MAX; i++)
        pieces[i].slide.duration = pieces[i].delay = 0;
    ui_redraw();
}

/* ---- laying the cards out ---- */

void card_table_begin(void)
{
    for (int i = 0; i < put_count; i++) {
        struct piece *piece = &pieces[put_order[i]];

        piece->start = seen_spot(piece);
        order_before[i] = put_order[i];
    }
    count_before = put_count;
    put_count = 0;
    for (int i = 0; i < PIECES_MAX; i++)
        pieces[i].delay = 0;
    card_table_unpick_all();
}

static void add_to_table(int id, struct spot start)
{
    if (!pieces[id].on_table && count_before < PIECES_MAX)
        order_before[count_before++] = id;
    pieces[id].on_table = true;
    pieces[id].start = start;
}

void card_table_put(int id, card_t card, int x, int y, bool face_up)
{
    struct piece *piece = &pieces[id];

    if (put_count == PIECES_MAX)
        return;
    if (!piece->on_table)
        add_to_table(id, (struct spot){ x, y, face_up });
    piece->card = card;
    piece->home = (struct spot){ x, y, face_up };
    put_order[put_count++] = id;
}

void card_table_delay(int piece, int ticks)
{
    pieces[piece].delay = ticks;
}

void card_table_enter_from(int piece, int x, int y)
{
    add_to_table(piece, (struct spot){ x, y, false });
}

static bool same_spot(struct spot a, struct spot b)
{
    return a.x == b.x && a.y == b.y && a.face_up == b.face_up;
}

static bool was_put(int id)
{
    for (int i = 0; i < put_count; i++)
        if (put_order[i] == id)
            return true;
    return false;
}

void card_table_end(void)
{
    for (int i = 0; i < put_count; i++) {
        struct piece *piece = &pieces[put_order[i]];
        bool moves = !same_spot(piece->start, piece->home);

        if (!moves)
            piece->delay = 0;
        ui_anim_start(&piece->slide, 0, 1000, moves ? SLIDE_TICKS : 0,
                      UI_EASE_OUT);
    }
    for (int i = 0; i < PIECES_MAX; i++)
        pieces[i].on_table = pieces[i].on_table && was_put(i);
    ui_redraw();
}

/* ---- picking ---- */

void card_table_pick(int piece)
{
    pieces[piece].picked = true;
}

void card_table_unpick_all(void)
{
    for (int i = 0; i < PIECES_MAX; i++)
        pieces[i].picked = false;
    lift_x = lift_y = 0;
}

static void redraw_picked(void)
{
    for (int i = 0; i < put_count; i++)
        if (pieces[put_order[i]].picked)
            ui_redraw_rect(rect_inset(
                with_shadow(card_table_seen(put_order[i])), -2, -2));
}

void card_table_lift(int dx, int dy)
{
    redraw_picked();
    lift_x = dx;
    lift_y = dy;
    redraw_picked();
}

void card_table_shake(int id)
{
    struct piece *piece = &pieces[id];

    piece->start = piece->home;
    piece->start.x += SHAKE_PIXELS;
    piece->delay = 0;
    ui_anim_start(&piece->slide, 0, 1000, SHAKE_TICKS, UI_EASE_BOUNCE);
    ui_redraw();
}

/* ---- drawing ---- */

/* How wide a card is seen while it turns over: its edge half way */
static int turned_width(const struct piece *piece)
{
    if (!is_moving(piece) || piece->start.face_up == piece->home.face_up)
        return 100;
    return MAX(abs(1000 - 2 * progress(piece)) / 10, 6);
}

static void draw_piece(const struct piece *piece)
{
    struct spot spot = seen_spot(piece);

    card_draw(spot.x, spot.y, piece->card, spot.face_up, turned_width(piece));
}

static void draw_above_table(const struct piece *piece)
{
    struct spot spot = seen_spot(piece);
    struct rect shadow = rect_offset(card_rect(spot.x, spot.y), SHADOW,
                                     SHADOW);

    if (turned_width(piece) == 100)
        ui_fill_alpha(shadow, 0x000000, SHADOW_OPACITY);
    draw_piece(piece);
}

static bool is_resting(const struct piece *piece)
{
    return !piece->picked && !is_moving(piece);
}

/* What the resting card that comes next leaves to be seen of one that rests:
 * in a pile nothing, in a column or a fan a strip */
static struct rect uncovered_part(const struct piece *piece,
                                  const struct piece *next)
{
    struct rect r = card_rect(piece->home.x, piece->home.y);
    int right = next->home.x - r.x, down = next->home.y - r.y;
    int corner = card_width / 8;        /* round, so more is seen there */

    if (right == 0 && down == 0)
        r.h = 0;
    else if (right == 0 && down > 0)
        r.h = MIN(r.h, down + corner);
    else if (down == 0 && right > 0)
        r.w = MIN(r.w, right + corner);
    return r;
}

/* What covers a card is known only from the front, so it is worked out for
 * all before they are drawn from the back */
static void draw_resting(void)
{
    static struct rect parts[PIECES_MAX];
    const struct piece *above = NULL;

    for (int i = put_count - 1; i >= 0; i--) {
        const struct piece *piece = &pieces[put_order[i]];

        parts[i].w = parts[i].h = 0;
        if (!is_resting(piece))
            continue;
        parts[i] = above ? uncovered_part(piece, above)
                         : card_rect(piece->home.x, piece->home.y);
        above = piece;
    }
    for (int i = 0; i < put_count; i++) {
        struct rect clip;

        if (rect_is_empty(parts[i]) || !ui_visible(parts[i]))
            continue;
        clip = ui_clip(parts[i]);
        draw_piece(&pieces[put_order[i]]);
        ui_clip_restore(clip);
    }
}

/* The part of the screen that a sliding card crosses */
static void animate_path(const struct piece *piece)
{
    struct rect from = card_rect(piece->start.x, piece->start.y);
    struct rect to = card_rect(piece->home.x, piece->home.y);
    struct rect path = rect_union(from, to);

    if (piece->picked)
        path = rect_offset(path, lift_x, lift_y);
    ui_animate(rect_inset(with_shadow(path), -SHAKE_PIXELS, -1));
}

/* Cards that wait lie as they did before, over those that rest */
static void draw_waiting(void)
{
    for (int i = 0; i < count_before; i++) {
        const struct piece *piece = &pieces[order_before[i]];

        if (piece->on_table && !piece->picked && is_waiting(piece)) {
            draw_piece(piece);
            animate_path(piece);
        }
    }
}

static void draw_sliding(void)
{
    for (int i = 0; i < put_count; i++) {
        const struct piece *piece = &pieces[put_order[i]];

        if (!piece->picked && is_moving(piece) && !is_waiting(piece)) {
            draw_above_table(piece);
            animate_path(piece);
        }
    }
}

static void draw_picked(void)
{
    for (int i = 0; i < put_count; i++) {
        const struct piece *piece = &pieces[put_order[i]];

        if (piece->picked) {
            draw_above_table(piece);
            if (is_moving(piece))
                animate_path(piece);
        }
    }
}

void card_table_draw(void)
{
    draw_resting();
    draw_waiting();
    draw_sliding();
    draw_picked();
}
