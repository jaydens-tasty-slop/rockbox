/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What can be tapped while a game draws only the parts that change */
#include "../../testing/check.h"
#include "../ui/ui_internal.h"

struct ui_metrics ui_metrics = { .target = 40 };

void ui_redraw_rect(struct rect r) { (void)r; }
void ui_hint_redraw(void) { }
void ui_damage_add(struct rect r) { (void)r; }
void ui_damage_is_all(void) { }

/* ---- a game with a button over its field ---- */

enum { LEAVE = 1, PIECE };

static const struct rect screen = { 0, 0, 240, 320 };
static const struct rect button = { 10, 0, 40, 40 };
static const struct rect field = { 0, 50, 240, 270 };
static const struct rect lower_half = { 0, 160, 240, 160 };

static struct rect piece = { 100, 100, 40, 40 };
static bool has_button = true, has_piece = true;

/* As the games do: what isn't in the part is skipped */
static void draw(struct rect part)
{
    ui_targets_begin();
    if (has_button && rect_overlaps(button, part))
        ui_target(button, LEAVE);
    if (has_piece && rect_overlaps(piece, part))
        ui_target(piece, PIECE);
    ui_targets_drawn(part);
    ui_targets_end();
}

static void start(void)
{
    ui_targets_forget();
    has_button = has_piece = true;
    piece = (struct rect){ 100, 100, 40, 40 };
    draw(screen);
}

static void test_a_part_leaves_the_others(void)
{
    start();
    draw(field);
    CHECK(ui_target_at(30, 20) == LEAVE);
    CHECK(ui_target_at(120, 120) == PIECE);
    draw(lower_half);
    CHECK(ui_target_at(30, 20) == LEAVE);
    CHECK(ui_target_at(120, 120) == PIECE);
}

static void test_what_is_gone_is_no_target(void)
{
    start();
    has_piece = false;
    draw(field);
    CHECK(ui_target_at(120, 120) == 0);
    CHECK(ui_target_at(30, 20) == LEAVE);
    has_button = false;
    draw(screen);
    CHECK(ui_target_at(30, 20) == 0);
}

static void test_what_moved_is_there_once(void)
{
    start();
    piece.y = 220;
    draw(lower_half);
    CHECK(ui_target_at(120, 240) == PIECE);
    CHECK(ui_target_at(120, 120) == 0);
}

static void test_targets_go_with_scrolled_pixels(void)
{
    start();
    ui_targets_move(field, 0, 30);
    CHECK(ui_target_at(120, 165) == PIECE);
    CHECK(ui_target_at(120, 105) == 0);
    CHECK(ui_target_at(30, 20) == LEAVE);
}

/* The YP3-T28M draws each part in strips */
static void test_strips(void)
{
    ui_targets_forget();
    has_button = has_piece = true;
    piece = (struct rect){ 100, 100, 40, 40 };
    for (int y = 0; y < 320; y += 24)
        draw((struct rect){ 0, y, 240, 24 });
    CHECK(ui_target_at(30, 20) == LEAVE);
    CHECK(ui_target_at(120, 120) == PIECE);
}

/* A list has a target above and below what it shows */
static void test_out_of_view(void)
{
    start();
    ui_targets_begin();
    ui_target_out_of_view(120, 330, 9);
    ui_targets_drawn(lower_half);
    ui_set_focus(PIECE);
    CHECK(ui_focus_can_move(UI_KEY_DOWN));
    draw(field);
    CHECK(!ui_focus_can_move(UI_KEY_DOWN));
}

static void test_more_than_fit(void)
{
    start();
    ui_targets_begin();
    for (int i = 0; i < 64; i++)
        ui_target((struct rect){ i % 5 * 48, 60 + i / 5 * 20, 40, 40 }, 10 + i);
    ui_targets_drawn(field);
    CHECK(ui_target_at(20, 65) == 10);
    draw(screen);
    CHECK(ui_target_at(30, 20) == LEAVE);
}

int main(void)
{
    test_a_part_leaves_the_others();
    test_what_is_gone_is_no_target();
    test_what_moved_is_there_once();
    test_targets_go_with_scrolled_pixels();
    test_strips();
    test_out_of_view();
    test_more_than_fit();
    return check_result();
}
