/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A coin that is tossed, and how often each side came. */
#include "dice.h"
#include "dice_random.h"
#include "dice_state.h"
#include "dice_polygon.h"
#include "lib/tilt/angle.h"

#define TOSS_TICKS (HZ * 11 / 10)
#define HALF_TURNS 8                    /* and one more for the other side */

enum { ID_TOSS = 1 };

/* 1000 to 0: what is left of the way */
static struct ui_anim flight;
static bool was_tails;                  /* before this toss */

/* ---- the coin ---- */

/* A head: two eyes, a nose and a smile. And a tail, curled. */
static const struct ui_stroke head[] = {
    { 33, 26, 33, 36 }, { 67, 26, 67, 36 }, { 51, 40, 46, 56 },
    { 46, 56, 52, 57 }, { 23, 60, 35, 75 }, { 35, 75, 50, 80 },
    { 50, 80, 65, 75 }, { 65, 75, 77, 60 },
}, tail[] = {
    { 16, 84, 42, 83 }, { 42, 83, 61, 74 }, { 61, 74, 73, 59 },
    { 73, 59, 75, 41 }, { 75, 41, 69, 25 }, { 69, 25, 56, 14 },
    { 56, 14, 40, 15 }, { 40, 15, 29, 26 }, { 29, 26, 29, 41 },
    { 29, 41, 39, 51 }, { 39, 51, 51, 48 }, { 51, 48, 54, 36 },
};

static void draw_disc(struct spot middle, int radius, int height,
                      ui_color color)
{
    struct spot corners[MAX_POLYGON_CORNERS];

    for (int i = 0; i < MAX_POLYGON_CORNERS; i++) {
        int angle = DEGREES(360) / MAX_POLYGON_CORNERS * i;
        corners[i] = (struct spot){ middle.x + radius * cosine(angle) / 1000,
                                    middle.y + height * sine(angle) / 1000 };
    }
    polygon_fill(corners, MAX_POLYGON_CORNERS, color);
}

/* `openness`: how much of the side is seen, in thousandths */
static void draw_coin(struct spot middle, int radius, int openness,
                      bool is_tails)
{
    const ui_color metal = is_tails ? 0xC9CED6 : 0xE8B94A;
    const ui_color rim = ui_mix(metal, 0x3A2A10, 45);
    int height = MAX(radius * openness / 1000, UI_SUBPIXELS(1));
    int thickness = radius * (1000 - openness) / 1000 / 9 + radius / 30;
    int side = radius * 13 / 10 / UI_SUBPIXELS(1);
    struct rect picture = {
        middle.x / UI_SUBPIXELS(1) - side / 2,
        middle.y / UI_SUBPIXELS(1) - side * openness / 2000,
        side, side * openness / 1000,
    };

    for (int down = thickness; down > 0; down -= UI_SUBPIXELS(1))
        draw_disc((struct spot){ middle.x, middle.y + down }, radius, height,
                  rim);
    draw_disc(middle, radius, height, ui_mix(metal, 0xFFFFFF, 45));
    draw_disc(middle, radius * 93 / 100, height * 93 / 100, metal);
    draw_disc(middle, radius * 80 / 100, height * 80 / 100,
              ui_mix(metal, 0xFFFFFF, 20));
    if (openness > 150)
        ui_strokes(picture, is_tails ? tail : head,
                   is_tails ? (int)ARRAYLEN(tail) : (int)ARRAYLEN(head),
                   MAX(side / 11, 2), ui_mix(metal, 0x2A1A08, 75));
}

static void draw_flying_coin(struct rect r)
{
    int left = ui_anim_value(&flight), done = 1000 - left;
    int half_turns = HALF_TURNS + (was_tails != state.coin_is_tails);
    int angle = DEGREES(180) / 1000 * half_turns * done;
    int openness = cosine(angle);
    int height = 4 * done * left / 1000;
    int radius = UI_SUBPIXELS(MIN(r.w, r.h)) * 36 / 100;
    bool other_side = openness < 0;
    struct spot ground = { UI_SUBPIXELS(rect_mid_x(r)),
                           UI_SUBPIXELS(rect_mid_y(r)) + radius / 5 };

    ui_circle_sub(ground.x + radius / 12, ground.y + radius / 8,
                  radius * (1000 - height / 3) / 1000, 0x000000,
                  60 - height / 25);
    ground.y -= height * radius * 6 / 10 / 1000;
    draw_coin(ground, radius * (1000 + height / 5) / 1000, abs(openness),
              was_tails != other_side);
    if (left > 0)
        ui_animate(r);
}

/* ---- the screen ---- */

/* The toss that is in the air isn't counted yet */
static void draw_count(struct rect r, ui_text_id label, int count,
                       bool is_last)
{
    char text[32];

    rb->snprintf(text, sizeof(text), ui_tr(label), count);
    ui_fill_round(r, ui_metrics.radius, ui_colors.surface);
    if (is_last) {
        ui_say_changes(r);
        ui_outline_round(r, ui_metrics.radius, UI_SMALL ? 1 : 2,
                         ui_colors.accent);
    }
    ui_text(r, text, is_last ? ui_colors.text : ui_colors.text_dim,
            UI_CENTER);
}

static void draw(void)
{
    struct rect area = ui_screen_area(), counts, card;
    bool flies = ui_anim_running(&flight), tails = state.coin_is_tails;
    bool is_known = !flies && state.heads + state.tails;

    ui_header(&area, ui_tr(TABLETOP_COIN), true);
    ui_button(ui_cut_button_row(&area), ui_tr(TABLETOP_TOSS), UI_PRIMARY,
              ID_TOSS);
    counts = rect_cut_bottom(&area, ui_metrics.text + ui_metrics.gap);
    draw_count(rect_column(counts, 0, 2, ui_metrics.gap), TABLETOP_HEADS,
               state.heads - (flies && !tails), is_known && !tails);
    draw_count(rect_column(counts, 1, 2, ui_metrics.gap), TABLETOP_TAILS,
               state.tails - (flies && tails), is_known && tails);
    rect_cut_bottom(&area, ui_metrics.gap);
    card = area;
    ui_fill_round(card, ui_metrics.radius, ui_colors.surface);
    draw_flying_coin(card);
    if (flies)
        ui_animate(counts);             /* they tell it at the end */
}

static void toss(void)
{
    was_tails = state.coin_is_tails;
    random_stir(*rb->current_tick);
    state.coin_is_tails = random_between(0, 1);
    if (state.coin_is_tails)
        state.tails++;
    else
        state.heads++;
    ui_anim_start(&flight, 1000, 0, TOSS_TICKS, UI_EASE_LINEAR);
    ui_log("coin %d", state.coin_is_tails);
}

static void enter(void)
{
    ui_set_tick_rate(dice_shake_rate());
}

static void tick(void)
{
    ui_set_tick_rate(dice_shake_rate());
    if (dice_was_shaken()) {
        toss();
        ui_redraw();
        ui_say_results();
    }
}

static void open_menu(void)
{
    const char *const entries[] = { ui_tr(TABLETOP_COUNT_FROM_NOTHING) };

    if (dice_menu(ui_tr(TABLETOP_COIN), entries, ARRAYLEN(entries)) == 0)
        state.heads = state.tails = 0;
}

static bool event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU)
        open_menu();
    else if (event->type == UI_ACTIVATE || event->type == UI_TOUCH_TAP)
        toss();
    else
        return false;
    return true;
}

void coin_open(void)
{
    static const struct ui_screen coin_screen = {
        .name = "coin", .enter = enter, .draw = draw, .event = event,
        .tick = tick,
    };

    was_tails = state.coin_is_tails;
    ui_push(&coin_screen);
}
