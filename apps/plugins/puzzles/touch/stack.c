/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "stack.h"
#include "memory.h"
#include "lib/ui/ui.h"

#ifdef HAVE_TOUCHSCREEN
#include "plugintexts/puzzles.h"
#define TOO_LARGE ui_tr(PUZZLES_TOO_LARGE)
#else
#define TOO_LARGE "Too large: there isn't enough memory"
#endif

/* What every search and the drawing around it need, and 1 KB to spare */
#define BASE_BYTES 2560

/* The memory a player has for the puzzle, the stack included */
enum memory { SMALL, MEDIUM, LARGE };

#define USUAL_STACK { 8, 8, 16 }        /* KB */

/* Games that can ask for more than there is, as measured on a Cortex-M (the
 * stack) and over many puzzles of each size (the heap). The search of the
 * first two calls itself once for every square or region. */
static const struct demanding_game {
    const char *name;
    int bytes_each;             /* of stack, for each such call */
    int stack[3];
    /* Of heap, for n squares: each * n + growth * n * n */
    struct heap_need { int each, growth; } usual, unreasonable;
} demanding_games[] = {
    { "Solo", 110, { 19, 32, 112 }, { 135, 0 }, { 490, 2 } },
    { "Map", 84, { 10, 20, 80 }, { 25, 0 }, { 25, 0 } },
    { "Rectangles", 0, USUAL_STACK, { 170, 2 }, { 170, 2 } },
    { "Galaxies", 0, USUAL_STACK, { 430, 0 }, { 350, 2 } },
    { "Mosaic", 0, USUAL_STACK, { 37, 0 }, { 37, 0 } },
};

/* ... and what every puzzle takes, the front end's own included */
#define BASE_HEAP 10000

static size_t stack_size;

static const struct demanding_game *demanding_game(void)
{
    for (size_t i = 0; i < ARRAYLEN(demanding_games); i++)
        if (!strcmp(demanding_games[i].name, thegame.name))
            return &demanding_games[i];
    return NULL;
}

size_t puzzle_stack_size(size_t free)
{
    static const int usual[3] = USUAL_STACK;
    const struct demanding_game *game = demanding_game();
    enum memory memory = free >= 256 * 1024 ? LARGE
                       : free >= 80 * 1024 ? MEDIUM : SMALL;

    stack_size = (game ? game->stack : usual)[memory] * 1024;
    return stack_size;
}

/* ---- what is too large ---- */

/* The size of a puzzle, as its game's settings have it */
struct kind {
    int width, height;
    int third;                  /* Map's regions */
    bool unreasonable;          /* the difficulty that is searched for most */
};

static bool is_unreasonable(const config_item *item)
{
    const char *choice;

    if (item->type != C_CHOICES || strcmp(item->name, "Difficulty"))
        return false;
    /* it is always the last */
    choice = item->u.choices.choicenames;
    for (int i = 0; i <= item->u.choices.selected && choice; i++)
        choice = strchr(choice + 1, item->u.choices.choicenames[0]);
    return !choice && item->u.choices.selected > 0;
}

static struct kind chosen_kind(midend *puzzle)
{
    char *title;
    config_item *items = midend_get_config(puzzle, CFG_SETTINGS, &title);
    struct kind kind = { atoi(items[0].u.string.sval),
                         atoi(items[1].u.string.sval) };

    if (items[2].type == C_STRING)
        kind.third = atoi(items[2].u.string.sval);
    for (config_item *item = items; item->type != C_END; item++)
        kind.unreasonable = kind.unreasonable || is_unreasonable(item);
    free_cfg(items);
    sfree(title);
    return kind;
}

/* Solo's settings are the size of its blocks */
static int squares(struct kind kind)
{
    int product = kind.width * kind.height;

    return strcmp(thegame.name, "Solo") ? product : product * product;
}

static bool stack_is_enough(const struct demanding_game *game,
                            struct kind kind)
{
    int depth = strcmp(thegame.name, "Map") ? squares(kind) : kind.third;

    return BASE_BYTES + depth * game->bytes_each <= (int)stack_size;
}

/* What half of such puzzles can be made with, and any of them played: when
 * one can't be made, others are tried. Where much depends on luck, few would
 * need the most. */
static bool heap_is_enough(const struct demanding_game *game,
                           struct kind kind)
{
    const struct heap_need *need = kind.unreasonable ? &game->unreasonable
                                                     : &game->usual;
    uint64_t n = squares(kind);
    uint64_t bytes = BASE_HEAP + need->each * n + need->growth * n * n;

    if (!strcmp(thegame.name, "Map"))
        bytes += 6 * kind.third * kind.third;
    return bytes <= heap_size();
}

bool accept_kind(midend *puzzle, game_params *before, bool chosen)
{
    const struct demanding_game *game = demanding_game();

    if (chosen && game) {
        struct kind kind = chosen_kind(puzzle);

        if (!stack_is_enough(game, kind) || !heap_is_enough(game, kind)) {
            ui_splash(HZ * 2, TOO_LARGE);
            midend_set_params(puzzle, before);
            chosen = false;
        }
    }
    thegame.free_params(before);
    return chosen;
}
