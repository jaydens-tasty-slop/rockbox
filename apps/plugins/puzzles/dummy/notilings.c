/*
 * Stand-ins for the hat, spectre and Penrose tilings (90 KB), for players
 * with little RAM. grid.c refers to them all, but Pearl has only square
 * grids. Loopy needs the real ones.
 */
#include "puzzles.h"
#include "hat.h"
#include "penrose.h"
#include "penrose-legacy.h"
#include "spectre.h"

static const char no_tiling[] = "Tiling not available";

void hat_tiling_randomise(struct HatPatchParams *params, int w, int h,
                          random_state *rs)
{
}

const char *hat_tiling_params_invalid(const struct HatPatchParams *params)
{
    return no_tiling;
}

void hat_tiling_generate(const struct HatPatchParams *params, int w, int h,
                         hat_tile_callback_fn cb, void *cbctx)
{
}

void spectre_tiling_randomise(struct SpectrePatchParams *params, int w, int h,
                              random_state *rs)
{
}

const char *spectre_tiling_params_invalid(
    const struct SpectrePatchParams *params)
{
    return no_tiling;
}

void spectre_tiling_generate(
    const struct SpectrePatchParams *params, int w, int h,
    spectre_tile_callback_fn cb, void *cbctx)
{
}

bool penrose_valid_letter(char c, int which)
{
    return false;
}

void penrose_tiling_randomise(struct PenrosePatchParams *params, int which,
                              int w, int h, random_state *rs)
{
}

const char *penrose_tiling_params_invalid(
    const struct PenrosePatchParams *params, int which)
{
    return no_tiling;
}

void penrose_tiling_generate(
    const struct PenrosePatchParams *params, int w, int h,
    penrose_tile_callback_fn cb, void *cbctx)
{
}

double penrose_legacy_vx(vector *vs, int i)
{
    return 0;
}

double penrose_legacy_vy(vector *vs, int i)
{
    return 0;
}

int penrose_legacy(penrose_legacy_state *state, int which, int angle)
{
    return 0;
}

void penrose_legacy_calculate_size(
    int which, int tilesize, int w, int h,
    double *required_radius, int *start_size, int *depth)
{
}
