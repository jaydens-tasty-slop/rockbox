/* SPDX-License-Identifier: GPL-2.0-or-later */
/* QR codes drawn as a camera would see them. "table" prints from which size
 * and up to how much blur they are read, which takes minutes. */
#include "plugin.h"
#include "qr_draw.h"
#include "../qr_read.h"

#define WIDTH 240
#define HEIGHT 296
#define MOST_CODES 12

static struct qr_code codes[MOST_CODES];
static int code_count;
static struct qr_work work;
static uint8_t *picture;        /* just as large as it's said to be */
static const char *looked_for;
static long looks_left;
static clock_t longest;
static int failed, checks;

#define CHECK(good, ...) do { \
        checks++; \
        if (!(good)) { \
            failed++; \
            printf("BAD line %d: ", __LINE__); \
            printf(__VA_ARGS__); \
            puts(""); \
        } \
    } while (0)

static bool is_looked_for(const char *text)
{
    return !strcmp(text, looked_for);
}

static bool is_any(const char *text)
{
    return text[0] || true;
}

static bool go_on(void)
{
    return looks_left-- > 0;
}

static bool is_read(const uint8_t *drawn, int width, int height, int look)
{
    clock_t start = clock();
    bool any, good;

    memcpy(picture, drawn, width * height);
    looks_left = 1000000;
    good = qr_read(&work, picture, width, height, &qr_looks[look],
                   is_looked_for, go_on, &any) != NULL;
    longest = MAX(longest, clock() - start);
    return good;
}

/* Turned, tilted and shifted a little, differently for each seed */
static struct shot free_hand(const struct qr_code *code, double pixels,
                             int seed)
{
    struct shot shot = plain_shot;
    double room = (WIDTH - pixels * (code->cells + 2) * 1.32) / 2;

    shot.pixels = pixels;
    shot.seed = seed;
    shot.noise = 4;
    shot.turn = seed % 10 * 4.3 - 20 + seed % 4 * 90;
    if (room < 0) {
        shot.turn = seed % 4 * 90 + seed % 5 - 2;
        room = 0;
    }
    shot.shift_x = (seed % 7 - 3) * room / 3;
    shot.shift_y = (seed % 5 - 2) * 8.3;
    shot.tilt = seed % 3 * 8;
    shot.tilt_towards = seed * 40;
    return shot;
}

/* ---- the table ---- */

#define SHOTS 10

enum { BLUR, NOISE, TILT, UNEVEN, CONTRAST, KINDS };

static void table_row(int kind, double amount, const char *name)
{
    static const double sizes[] = { 1.5, 1.75, 2, 2.3, 2.6, 3, 3.5, 4, 5 };
    uint8_t *drawn = malloc(WIDTH * HEIGHT);

    printf("%-26s", name);
    for (unsigned s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        int read = 0, of = 0;
        for (int i = 0; i < SHOTS * code_count; i++) {
            const struct qr_code *code = &codes[i % code_count];
            struct shot shot = free_hand(code, sizes[s], i / code_count);

            if (sizes[s] * (code->cells + 2) > WIDTH)
                continue;
            shot.blur = kind == BLUR ? amount : 0.6;
            if (kind == NOISE)
                shot.noise = amount;
            if (kind == TILT)
                shot.tilt = amount;
            if (kind == UNEVEN)
                shot.uneven = amount;
            if (kind == CONTRAST) {
                shot.black = 128 - amount / 2;
                shot.white = 128 + amount / 2;
            }
            qr_draw(code, &shot, drawn, WIDTH, HEIGHT);
            looked_for = code->text;
            of++;
            read += is_read(drawn, WIDTH, HEIGHT, 0) ||
                    is_read(drawn, WIDTH, HEIGHT, 2);
        }
        printf(of ? "%5d" : "    -", of ? read * 100 / of : 0);
        fflush(stdout);
    }
    puts("");
    free(drawn);
}

static void table(int part)
{
    static const struct { int kind; double amount; const char *name; } rows[] = {
        { BLUR, 0, "blur 0" }, { BLUR, 0.6, "blur 0.6 pixels" },
        { BLUR, 1, "blur 1.0" }, { BLUR, 1.4, "blur 1.4" },
        { BLUR, 1.8, "blur 1.8" }, { BLUR, 2.4, "blur 2.4" },
        { NOISE, 8, "noise 8 of 255" }, { NOISE, 15, "noise 15" },
        { NOISE, 25, "noise 25" }, { NOISE, 40, "noise 40" },
        { TILT, 25, "tilted 25 degrees" }, { TILT, 35, "tilted 35" },
        { TILT, 45, "tilted 45" },
        { UNEVEN, 0.5, "light falls off by half" },
        { UNEVEN, 0.8, "light falls off to a fifth" },
        { CONTRAST, 80, "black and white 80 apart" },
        { CONTRAST, 40, "black and white 40 apart" },
    };

    printf("%-26s  1.5 1.75    2  2.3  2.6    3  3.5    4    5\n",
           "read of 100, pixels a cell");
    for (unsigned i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
        if (part < 0 || (int)i % 4 == part)
            table_row(rows[i].kind, rows[i].amount, rows[i].name);
}

/* ---- the checks ---- */

static void check_reading(void)
{
    uint8_t *drawn = malloc(WIDTH * HEIGHT);

    for (int i = 0; i < code_count * 6; i++) {
        const struct qr_code *code = &codes[i % code_count];
        struct shot shot = free_hand(code, i % 2 ? 3 : 2.6, i);

        shot.blur = 0.6;
        looked_for = code->text;
        shot.uneven = i % 3 * 0.3;
        shot.light_on_dark = i % 5 == 0;
        qr_draw(code, &shot, drawn, WIDTH, HEIGHT);
        CHECK(is_read(drawn, WIDTH, HEIGHT, shot.light_on_dark),
              "shot %d of %d cells", i, code->cells);
    }

    /* another text than the one looked for */
    bool any;
    const char *text;
    struct shot shot = plain_shot;
    qr_draw(&codes[0], &shot, drawn, WIDTH, HEIGHT);
    looked_for = "";
    memcpy(picture, drawn, WIDTH * HEIGHT);
    looks_left = 1000000;
    text = qr_read(&work, picture, WIDTH, HEIGHT, &qr_looks[0],
                   is_looked_for, go_on, &any);
    CHECK(!text && any, "an unwanted code");
    memcpy(picture, drawn, WIDTH * HEIGHT);
    text = qr_read(&work, picture, WIDTH, HEIGHT, &qr_looks[0], is_any,
                   go_on, &any);
    CHECK(text && any && !strcmp(text, codes[0].text), "any code");
    /* stopped at once */
    memcpy(picture, drawn, WIDTH * HEIGHT);
    looks_left = 0;
    CHECK(!qr_read(&work, picture, WIDTH, HEIGHT, &qr_looks[0], is_any,
                   go_on, &any), "stopped");
    free(drawn);
}

static int pick(int below)
{
    return rand() % below;
}

/* Things that go wrong on a picture, and things nobody would think of */
static void damage(uint8_t *p, int width, int height)
{
    int x = pick(width), y = pick(height);
    int w = pick(width - x) + 1, h = pick(height - y) + 1;
    int kind = pick(8), much = pick(256);

    for (int row = y; row < y + h; row++)
        for (int column = x; column < x + w; column++) {
            uint8_t *at = &p[row * width + column];
            switch (kind) {
            case 0: *at = much; break;
            case 1: *at = 255 - *at; break;
            case 2: *at = pick(256); break;
            case 3: *at = p[pick(row + 1) * width + column]; break;
            case 4: *at = *at > much ? 255 : 0; break;
            case 5: *at = p[row * width + (column + row * much / 64) % width];
                    break;
            case 6: if (pick(256) < much) *at = pick(2) * 255; break;
            case 7: *at = ((column / (much % 13 + 1)) ^
                           (row / (much % 11 + 1))) & 1 ? 255 : 0; break;
            }
        }
}

static void check_damaged(int rounds, int seconds)
{
    enum { DRAWN = 24 };
    uint8_t *drawn[DRAWN], *copy = malloc(WIDTH * HEIGHT);
    int read = 0, done = 0;
    time_t end = time(NULL) + seconds;

    for (int i = 0; i < DRAWN; i++) {
        struct shot shot = free_hand(&codes[i % code_count], 3, i);
        drawn[i] = malloc(WIDTH * HEIGHT);
        qr_draw(&codes[i % code_count], &shot, drawn[i], WIDTH, HEIGHT);
    }
    longest = 0;
    if (seconds)
        rounds = 0;
    for (int i = 0; i < rounds || time(NULL) < end; i++) {
        int which = pick(DRAWN), width = WIDTH, height = HEIGHT;
        memcpy(copy, drawn[which], WIDTH * HEIGHT);
        if (pick(4) == 0) {     /* another shape, then it's no code */
            width = QR_LEAST_SIDE + pick(WIDTH - QR_LEAST_SIDE);
            height = QR_LEAST_SIDE + pick(HEIGHT - QR_LEAST_SIDE);
        }
        for (int times = pick(5); times > 0; times--)
            damage(copy, width, height);
        /* ends just where the picture ends */
        free(picture);
        picture = malloc(width * height);
        looked_for = codes[which % code_count].text;
        read += is_read(copy, width, height, pick(QR_LOOKS));
        done++;
    }
    free(picture);
    picture = malloc(WIDTH * HEIGHT);
    printf("%d damaged pictures, %d still read, the longest took %.1f ms\n",
           done, read, longest * 1000.0 / CLOCKS_PER_SEC);
    for (int i = 0; i < DRAWN; i++)
        free(drawn[i]);
    free(copy);
}

int main(int count, char **words)
{
    const char *what = count > 2 ? words[2] : "";
    FILE *file = fopen(words[1], "r");

    while (code_count < MOST_CODES && qr_code_read(file, &codes[code_count]))
        code_count++;
    fclose(file);
    picture = malloc(WIDTH * HEIGHT);
    if (!strcmp(what, "table")) {
        table(count > 3 ? atoi(words[3]) : -1);
        return 0;
    }
    if (!strcmp(what, "damaged")) {
        srand(time(NULL));
        check_damaged(0, atoi(words[3]));
    }
    else {
        check_reading();
        check_damaged(2000, 0);
    }
    free(picture);
    printf("%d checks, %d FAILED\n", checks, failed);
    return failed != 0;
}
