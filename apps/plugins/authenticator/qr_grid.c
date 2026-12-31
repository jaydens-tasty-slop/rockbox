/* SPDX-License-Identifier: GPL-2.0-or-later */
/* All in integers: the players that need this have no floating point unit. */
#include "plugin.h"
#include "qr_grid.h"

/* Places on the code are in tenths of a cell */
#define CELL 10
#define CAPSTONE_MIDDLE 35      /* from the code's edge */
#define ALIGNMENT_MIDDLE 65     /* the last alignment pattern's */

#define CELLS_OF(version) ((version) * 4 + 17)
#define SMALLEST_CODE CELLS_OF(1)

static int square_of_length(struct quirc_point v)
{
    return v.x * v.x + v.y * v.y;
}

static int64_t cross(struct quirc_point a, struct quirc_point b)
{
    return (int64_t)a.x * b.y - (int64_t)a.y * b.x;
}

static struct quirc_point minus(struct quirc_point a, struct quirc_point b)
{
    return (struct quirc_point) { a.x - b.x, a.y - b.y };
}

/* ---- three capstones ---- */

/* false: these can't be a code's corners, however it's turned and tilted */
static bool corners_make(const struct quirc_capstone *corner,
                         const struct quirc_capstone *one,
                         const struct quirc_capstone *other,
                         struct qr_corners *corners)
{
    struct quirc_point a = minus(one->center, corner->center);
    struct quirc_point b = minus(other->center, corner->center);
    int a_square = square_of_length(a), b_square = square_of_length(b);
    int longer = MAX(a_square, b_square), shorter = MIN(a_square, b_square);
    int least_cell = MIN(corner->cell, MIN(one->cell, other->cell));
    int most_cell = MAX(corner->cell, MAX(one->cell, other->cell));
    int skew;                   /* 100 times the angle's cosine, about */

    /* the sides differ by at most a half, the cells by three quarters */
    if (longer / 9 * 4 > shorter || most_cell * 4 > least_cell * 7)
        return false;
    skew = abs((a.x * b.x + a.y * b.y) / (longer / 100 + 1));
    if (skew > 40)
        return false;
    /* from the smallest code to the largest, and a third more */
    corners->cell = (corner->cell + one->cell + other->cell) / 3;
    if (corners->cell == 0 ||
            shorter < square_of_length((struct quirc_point)
                { corners->cell * (SMALLEST_CODE - 7) * 3 / 4, 0 }) ||
            longer / (QUIRC_MAX_GRID_SIZE * QUIRC_MAX_GRID_SIZE) >
                corners->cell * corners->cell * 2)
        return false;

    corners->top_left = corner->center;
    /* from top right to bottom left the way is clockwise */
    corners->top_right = cross(a, b) > 0 ? one->center : other->center;
    corners->bottom_left = cross(a, b) > 0 ? other->center : one->center;
    corners->badness = skew + 100 - shorter / (longer / 100 + 1);
    return true;
}

int qr_find_corners(const struct quirc *q, struct qr_corners *found, int most)
{
    int count = 0;

    for (int corner = 0; corner < q->num_capstones; corner++)
        for (int one = 0; one < q->num_capstones; one++)
            for (int other = one + 1; other < q->num_capstones; other++) {
                struct qr_corners corners;
                int at;

                if (corner == one || corner == other ||
                        !corners_make(&q->capstones[corner],
                            &q->capstones[one], &q->capstones[other],
                            &corners))
                    continue;
                for (at = count; at > 0 &&
                         found[at - 1].badness > corners.badness; at--)
                    if (at < most)
                        found[at] = found[at - 1];
                if (at < most)
                    found[at] = corners;
                if (count < most)
                    count++;
            }
    return count;
}

/* ---- from the code to the picture ---- */

/* The place (u, v) on the code is on the picture
 *     x = (c[0]*u + c[1]*v + c[2]) / (c[6]*u + c[7]*v + c[8])
 *     y = (c[3]*u + c[4]*v + c[5]) / (c[6]*u + c[7]*v + c[8]) */
struct view {
    int32_t c[9];
};

/* What fixes a view: the capstones' middles and the last alignment
 * pattern's, whether that has been found or guessed */
enum { TOP_LEFT, TOP_RIGHT, BOTTOM_LEFT, ALIGNMENT, FIXED_PLACES };

struct grid {
    struct quirc_point places[FIXED_PLACES];
    int cells;                  /* a side */
    int score;
};

/* Scales the numbers alike to at most 30 bits */
static void scale_down(const int64_t *from, int32_t *to, int count)
{
    int64_t largest = 0;
    int shift = 0;

    for (int i = 0; i < count; i++)
        largest = MAX(largest, from[i] < 0 ? -from[i] : from[i]);
    while (largest >> (30 + shift))
        shift++;
    for (int i = 0; i < count; i++)
        to[i] = from[i] >> shift;
}

/* With s and t from 0 to 1 between the capstones, a point is
 *     ((1-s-t)*w*B + s*a*A + t*b*C) / ((1-s-t)*w + s*a + t*b)
 * where B, A and C are the top left, top right and bottom left middles, and
 * the weights w, a, b put the alignment pattern in its place P. Places have
 * 14 bits, so the weights have 36 and the numbers below 61.
 * false: no such view, the four places are in a line or the like. */
static bool view_make(struct view *view, const struct grid *grid)
{
    const struct quirc_point *B = &grid->places[TOP_LEFT];
    const struct quirc_point *A = &grid->places[TOP_RIGHT];
    const struct quirc_point *C = &grid->places[BOTTOM_LEFT];
    struct quirc_point to_a = minus(*A, grid->places[ALIGNMENT]);
    struct quirc_point to_c = minus(*C, grid->places[ALIGNMENT]);
    struct quirc_point from_b = minus(grid->places[ALIGNMENT], *B);
    int side = grid->cells * CELL - 2 * CAPSTONE_MIDDLE;
    int inner = grid->cells * CELL - CAPSTONE_MIDDLE - ALIGNMENT_MIDDLE;
    int64_t w = inner / CELL * cross(to_a, to_c);
    int64_t a = (side - 2 * inner) / CELL * cross(from_b, to_c);
    int64_t b = (side - 2 * inner) / CELL * cross(to_a, from_b);
    int64_t n[9];

    if (w < 0) {
        w = -w;
        a = -a;
        b = -b;
    }
    if (w <= 0 || a <= 0 || b <= 0)
        return false;
    n[6] = a - w;
    n[7] = b - w;
    n[8] = (side + 2 * CAPSTONE_MIDDLE) * w - CAPSTONE_MIDDLE * (a + b);
    n[0] = a * A->x - w * B->x;
    n[1] = b * C->x - w * B->x;
    n[2] = (side + 2 * CAPSTONE_MIDDLE) * w * B->x -
           CAPSTONE_MIDDLE * (a * A->x + b * C->x);
    n[3] = a * A->y - w * B->y;
    n[4] = b * C->y - w * B->y;
    n[5] = (side + 2 * CAPSTONE_MIDDLE) * w * B->y -
           CAPSTONE_MIDDLE * (a * A->y + b * C->y);
    scale_down(n, view->c, 9);
    return true;
}

/* 1 black, -1 white, 0 outside the picture */
static int pixel_at(const struct quirc *q, int x, int y)
{
    if (x < 0 || y < 0 || x >= q->w || y >= q->h)
        return 0;
    return q->pixels[y * q->w + x] != QUIRC_PIXEL_WHITE ? 1 : -1;
}

static int view_pixel(const struct quirc *q, const struct view *view,
                      int u, int v)
{
    const int32_t *c = view->c;
    int64_t under = (int64_t)c[6] * u + (int64_t)c[7] * v + c[8];
    int64_t x = (int64_t)c[0] * u + (int64_t)c[1] * v + c[2];
    int64_t y = (int64_t)c[3] * u + (int64_t)c[4] * v + c[5];

    if (under <= 0 || x < 0 || y < 0 ||
            x >= under * (q->w * QUIRC_PART) ||
            y >= under * (q->h * QUIRC_PART))
        return 0;
    /* now 32 bits do, which the players divide in one instruction */
    while (under >> 18) {
        under >>= 4;
        x >>= 4;
        y >>= 4;
    }
    if (under == 0)
        return 0;
    return pixel_at(q, (uint32_t)x / (uint32_t)under / QUIRC_PART,
                    (uint32_t)y / (uint32_t)under / QUIRC_PART);
}

/* From -9, all white, to 9 */
static int cell_score(const struct quirc *q, const struct view *view,
                      int column, int row)
{
    static const uint8_t at[] = { 3, 5, 7 };
    int score = 0;

    for (unsigned i = 0; i < 9; i++)
        score += view_pixel(q, view, column * CELL + at[i % 3],
                            row * CELL + at[i / 3]);
    return score;
}

/* ---- how well a grid fits ---- */

/* The square of cells at this distance from the middle */
static int ring_score(const struct quirc *q, const struct view *view,
                      int column, int row, int distance)
{
    int score = 0;

    for (int i = -distance; i < distance; i++) {
        score += cell_score(q, view, column + i, row - distance);
        score += cell_score(q, view, column + distance, row + i);
        score += cell_score(q, view, column - i, row + distance);
        score += cell_score(q, view, column - distance, row - i);
    }
    return score;
}

static int alignment_score(const struct quirc *q, const struct view *view,
                           int column, int row)
{
    return cell_score(q, view, column, row) -
           ring_score(q, view, column, row, 1) +
           ring_score(q, view, column, row, 2);
}

/* The cells that every code of this size has, in parts of 1000: what of
 * them is as it should be, less what isn't */
static int grid_score(const struct quirc *q, const struct grid *grid)
{
    const struct quirc_version_info *version =
        &quirc_version_db[(grid->cells - 17) / 4];
    int score = 0, cells = 0, patterns = 0;
    int last = grid->cells - 4;
    struct view view;

    if (!view_make(&view, grid))
        return -1000;
    for (int i = 8; i < grid->cells - 8; i++) {
        int along = cell_score(q, &view, i, 6) + cell_score(q, &view, 6, i);
        score += i & 1 ? -along : along;
        cells += 2;
    }
    /* the capstones' own middles are right anyway: their edges */
    score += ring_score(q, &view, 3, 3, 3) - ring_score(q, &view, 3, 3, 2);
    score += ring_score(q, &view, last, 3, 3) -
             ring_score(q, &view, last, 3, 2);
    score += ring_score(q, &view, 3, last, 3) -
             ring_score(q, &view, 3, last, 2);
    cells += 3 * (24 + 16);

    while (patterns < QUIRC_MAX_ALIGNMENT && version->apat[patterns])
        patterns++;
    for (int i = 0; i < patterns; i++)
        for (int j = 0; j < patterns; j++) {
            /* three corners have capstones */
            if ((i == 0 || j == 0) && (i == 0 || i == patterns - 1) &&
                    (j == 0 || j == patterns - 1))
                continue;
            score += alignment_score(q, &view, version->apat[i],
                                     version->apat[j]);
            cells += 25;
        }
    return score * 1000 / (cells * 9);
}

/* Moves the four places a little for as long as that's better */
static void grid_refine(const struct quirc *q, struct grid *grid)
{
    for (int step = QUIRC_PART; step > 1; step /= 2)
        for (int again = 0; again < 3; again++) {
            int before = grid->score;
            for (int i = 0; i < FIXED_PLACES * 4; i++) {
                struct quirc_point *place = &grid->places[i / 4];
                struct quirc_point old = *place;
                int score;

                if (i & 1)
                    place->x += i & 2 ? step : -step;
                else
                    place->y += i & 2 ? step : -step;
                score = grid_score(q, grid);
                if (score > grid->score)
                    grid->score = score;
                else
                    *place = old;
            }
            if (grid->score == before)
                break;
        }
}

/* ---- the alignment pattern ---- */

#define MOST_PATTERNS 3

struct pattern {
    struct quirc_point place;
    int score;
};

/* Looks around the place where it would be on a code that isn't tilted */
static int find_alignment(const struct quirc *q,
                          const struct qr_corners *corners, int cells,
                          struct pattern *found)
{
    struct quirc_point a = minus(corners->top_right, corners->top_left);
    struct quirc_point b = minus(corners->bottom_left, corners->top_left);
    int side = cells - 7, inner = cells - 10, count = 0;
    struct quirc_point guess = {
        corners->top_left.x + (a.x + b.x) * inner / side,
        corners->top_left.y + (a.y + b.y) * inner / side
    };
    int reach = corners->cell * (2 + cells / 8) / QUIRC_PART;
    struct quirc_point offsets[25];

    for (int i = 0; i < 25; i++) {
        int along = i % 5 - 2, down = i / 5 - 2;
        offsets[i].x = (a.x * along + b.x * down) / side;
        offsets[i].y = (a.y * along + b.y * down) / side;
    }
    for (int i = 0; i < (2 * reach + 1) * (2 * reach + 1); i++) {
        int across = i % (2 * reach + 1) - reach;
        int down = i / (2 * reach + 1) - reach;
        struct quirc_point place = {
            guess.x + across * QUIRC_PART, guess.y + down * QUIRC_PART
        };
        int score = 0, at, last;

        for (int k = 0; k < 25; k++) {
            int ring = MAX(abs(k % 5 - 2), abs(k / 5 - 2));
            int pixel = pixel_at(q,
                (place.x + offsets[k].x) >> 3, (place.y + offsets[k].y) >> 3);
            score += ring == 1 ? -pixel : pixel;
        }
        if (score < 13)
            continue;
        /* of equals the nearer one */
        score = score * 64 - (abs(across) + abs(down)) * 64 / reach;

        /* one of each heap that lies together, the best first */
        for (at = 0; at < count; at++)
            if (square_of_length(minus(found[at].place, place)) <
                    corners->cell * corners->cell * 4)
                break;
        if (at < count && found[at].score >= score)
            continue;
        last = at < count ? at : MIN(count, MOST_PATTERNS - 1);
        if (at == count && count == MOST_PATTERNS &&
                found[last].score >= score)
            continue;
        if (at == count && count < MOST_PATTERNS)
            count++;
        for (; last > 0 && found[last - 1].score < score; last--)
            found[last] = found[last - 1];
        found[last].place = place;
        found[last].score = score;
    }
    return count;
}

/* ---- all of it ---- */

static int guess_version(const struct qr_corners *corners)
{
    struct quirc_point a = minus(corners->top_right, corners->top_left);
    struct quirc_point b = minus(corners->bottom_left, corners->top_left);
    int square = square_of_length(a) / 2 + square_of_length(b) / 2;
    int version = 1;

    /* the first whose middle to the next is beyond */
    while (version < QUIRC_MAX_VERSION &&
           square_of_length((struct quirc_point)
               { corners->cell * (CELLS_OF(version) - 7 + 2), 0 }) < square)
        version++;
    return version;
}

static void keep_best(struct grid *best, int *count, const struct grid *grid)
{
    int at;

    for (at = *count; at > 0 && best[at - 1].score < grid->score; at--)
        if (at < QR_MOST_ATTEMPTS)
            best[at] = best[at - 1];
    if (at < QR_MOST_ATTEMPTS)
        best[at] = *grid;
    if (*count < QR_MOST_ATTEMPTS)
        ++*count;
}

bool qr_read_cells(const struct quirc *q, const struct qr_corners *corners,
                   int attempt, struct quirc_code *code)
{
    int middle = guess_version(corners), count = 0, patterns, i = 0;
    struct pattern pattern[MOST_PATTERNS + 1];
    struct grid best[QR_MOST_ATTEMPTS];
    struct view view;

    patterns = find_alignment(q, corners, CELLS_OF(middle), pattern);
    for (int version = MAX(1, middle - 2);
            version <= MIN(QUIRC_MAX_VERSION, middle + 2); version++) {
        int cells = CELLS_OF(version);
        struct grid grid = { .cells = cells };
        struct quirc_point *place = grid.places;

        place[TOP_LEFT] = corners->top_left;
        place[TOP_RIGHT] = corners->top_right;
        place[BOTTOM_LEFT] = corners->bottom_left;
        /* the last one: as if the code weren't tilted */
        pattern[patterns].place.x = place[TOP_LEFT].x +
            (place[TOP_RIGHT].x + place[BOTTOM_LEFT].x -
             2 * place[TOP_LEFT].x) * (cells - 10) / (cells - 7);
        pattern[patterns].place.y = place[TOP_LEFT].y +
            (place[TOP_RIGHT].y + place[BOTTOM_LEFT].y -
             2 * place[TOP_LEFT].y) * (cells - 10) / (cells - 7);
        for (int k = 0; k <= patterns; k++) {
            place[ALIGNMENT] = pattern[k].place;
            grid.score = grid_score(q, &grid);
            keep_best(best, &count, &grid);
        }
    }
    if (attempt >= count)
        return false;
    grid_refine(q, &best[attempt]);
    if (!view_make(&view, &best[attempt]))
        return false;

    memset(code, 0, sizeof(*code));
    code->size = best[attempt].cells;
    for (int row = 0; row < code->size; row++)
        for (int column = 0; column < code->size; column++, i++)
            if (cell_score(q, &view, column, row) > 0)
                code->cell_bitmap[i >> 3] |= 1 << (i & 7);
    return true;
}
