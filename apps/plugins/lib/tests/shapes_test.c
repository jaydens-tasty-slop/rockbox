/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The library's shapes are drawn in runs of pixels. Here is what they are, a
 * pixel at a time from its distance, and every pixel has to be the same. */
#include "../../testing/check.h"
#include "../ui/ui_internal.h"

#define SHAPES 20000            /* of each kind */

static fb_data screen[LCD_HEIGHT][LCD_WIDTH], wanted[LCD_HEIGHT][LCD_WIDTH];

/* ---- the player ---- */

static struct viewport *set_viewport(struct viewport *viewport)
{
    static struct frame_buffer_t buffer = { screen[0], LCD_WIDTH };
    static struct viewport whole = { &buffer };

    (void)viewport;
    return &whole;
}

static const struct plugin_api api = { set_viewport, strcmp };
const struct plugin_api *rb = &api;
struct ui_colors ui_colors;
struct ui_metrics ui_metrics;

void ui_look_load(void) {}
int ui_aligned(struct rect r, int width, enum ui_align align)
{
    (void)width, (void)align;           /* no digits are drawn here */
    return r.x;
}
void ui_redraw_rect(struct rect r) { (void)r; }

/* ---- what is wanted ---- */

static int one_channel(int under, int over, int opacity)
{
    if (opacity == 255)
        return over;
    return under + ((over - under) * opacity + 127) / 255;
}

static void want_pixel(int x, int y, ui_color color, int opacity)
{
    fb_data under = wanted[y][x];

    if (opacity <= 0)
        return;
    wanted[y][x] = LCD_RGBPACK(
        one_channel(RGB_UNPACK_RED(under), color >> 16, opacity),
        one_channel(RGB_UNPACK_GREEN(under), color >> 8 & 0xff, opacity),
        one_channel(RGB_UNPACK_BLUE(under), color & 0xff, opacity));
}

/* `distance`: of the pixel's centre from the shape's edge, inside below 0 */
static void want_covered(int x, int y, int distance, ui_color color,
                         int opacity)
{
    want_pixel(x, y, color, ui_clamp(8 - distance, 0, 16) * opacity / 16);
}

static int length_of(int x, int y)
{
    return ui_square_root(x * x + y * y);
}

static int distance_from_line(const int ends[4], int x, int y)
{
    int across = ends[2] - ends[0], down = ends[3] - ends[1];
    int from_x = x - ends[0], from_y = y - ends[1];
    int along = from_x * across + from_y * down;

    if (along <= 0)
        return length_of(from_x, from_y);
    if (along >= across * across + down * down)
        return length_of(x - ends[2], y - ends[3]);
    return abs(from_x * down - from_y * across) / length_of(across, down);
}

/* ---- */

static int random_from(int low, int high)
{
    return low + rand() % (high - low + 1);
}

static ui_color random_color(void)
{
    return rand() & 0xFFFFFF;
}

static int random_opacity(void)
{
    return rand() % 2 ? 255 : random_from(0, 255);
}

/* A picture to draw on, and the part of it that may change */
static struct rect start_picture(void)
{
    fb_data colors[] = { rand(), rand(), rand() };

    for (int y = 0; y < LCD_HEIGHT; y++)
        for (int x = 0; x < LCD_WIDTH; x++)
            screen[y][x] = colors[(x + y) / 7 % ARRAYLEN(colors)];
    memcpy(wanted, screen, sizeof(wanted));
    ui_surface_init();
    if (rand() % 2)
        ui_clip((struct rect){ random_from(0, 60), random_from(0, 50),
                               random_from(1, 60), random_from(1, 50) });
    return ui_clip_get();
}

#define EACH_PIXEL(area, x, y) \
    for (int y = (area).y; y < rect_bottom(area); y++) \
        for (int x = (area).x; x < rect_right(area); x++)

static bool same_pictures(void)
{
    return !memcmp(screen, wanted, sizeof(wanted));
}

static bool fill_is_right(void)
{
    struct rect clip = start_picture();
    struct rect r = { random_from(-20, 90), random_from(-20, 70),
                      random_from(-2, 70), random_from(-2, 40) };
    ui_color color = random_color();
    int opacity = random_opacity();

    ui_fill_alpha(r, color, opacity);
    EACH_PIXEL(clip, x, y)
        if (rect_contains(r, x, y))
            want_pixel(x, y, color, opacity);
    return same_pictures();
}

static bool circle_is_right(void)
{
    struct rect clip = start_picture();
    int center_x = random_from(-300, 1900), center_y = random_from(-300, 1600);
    int radius = random_from(8, 700), opacity = random_opacity();
    ui_color color = random_color();

    ui_circle_sub(center_x, center_y, radius, color, opacity);
    EACH_PIXEL(clip, x, y)
        want_covered(x, y, length_of(PIXEL_CENTER(x) - center_x,
                                     PIXEL_CENTER(y) - center_y) - radius,
                     color, opacity);
    return same_pictures();
}

static bool ring_is_right(void)
{
    struct rect clip = start_picture();
    int center_x = random_from(-20, 120), center_y = random_from(-20, 100);
    int radius = random_from(1, 60), thickness = random_from(1, 12);
    int half = UI_SUBPIXELS(thickness) / 2, middle = radius * 16 - half;
    ui_color color = random_color();

    ui_ring(center_x, center_y, radius, thickness, color);
    EACH_PIXEL(clip, x, y) {
        int from_center = length_of(PIXEL_CENTER(x) - center_x * 16,
                                    PIXEL_CENTER(y) - center_y * 16);
        want_covered(x, y, abs(from_center - middle) - half, color, 255);
    }
    return same_pictures();
}

static bool line_is_right(void)
{
    struct rect clip = start_picture();
    int ends[4] = { random_from(-300, 1900), random_from(-300, 1600),
                    random_from(-300, 1900), random_from(-300, 1600) };
    int thickness = random_from(16, 400), opacity = random_opacity();
    ui_color color = random_color();

    ui_line_sub(ends[0], ends[1], ends[2], ends[3], thickness, color, opacity);
    EACH_PIXEL(clip, x, y)
        want_covered(x, y, distance_from_line(ends, PIXEL_CENTER(x),
                                              PIXEL_CENTER(y)) - thickness / 2,
                     color, opacity);
    return same_pictures();
}

static bool covered_row_is_right(void)
{
    struct rect clip = start_picture();
    unsigned char covered[60];
    int left = random_from(-40, 110), row = random_from(-10, 90);
    int count = random_from(0, ARRAYLEN(covered));
    ui_color color = random_color();

    for (int i = 0; i < count; i++)
        covered[i] = random_from(0, 1) ? 255 * random_from(0, 1)
                                       : random_from(0, 255);
    ui_cover_row(left, row, covered, count, color);
    EACH_PIXEL(clip, x, y)
        if (y == row && x >= left && x < left + count)
            want_pixel(x, y, color, covered[x - left]);
    return same_pictures();
}

static int count_wrong(bool (*is_right)(void))
{
    int wrong = 0;

    for (int i = 0; i < SHAPES; i++)
        wrong += !is_right();
    return wrong;
}

int main(void)
{
    CHECK_NUMBER(count_wrong(fill_is_right), 0);
    CHECK_NUMBER(count_wrong(covered_row_is_right), 0);
    CHECK_NUMBER(count_wrong(circle_is_right), 0);
    CHECK_NUMBER(count_wrong(ring_is_right), 0);
    CHECK_NUMBER(count_wrong(line_is_right), 0);
    return check_result();
}
