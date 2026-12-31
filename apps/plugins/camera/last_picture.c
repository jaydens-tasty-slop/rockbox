/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "last_picture.h"
#include "memory.h"
#include "picture_file.h"

/* The picture is read so large that a square of its middle fills the button:
 * for the widest shapes, which are 16:9 */
#define READ_WIDTH (LAST_PICTURE_SIZE * 16 / 9 + 1)

static fb_data pixels[LAST_PICTURE_SIZE * LAST_PICTURE_SIZE];
static enum { SHOWS_NOTHING, SHOWS_SIGN, SHOWS_PICTURE } shows;
static bool is_video;
static struct ui_anim growth;           /* percent */

static void keep_middle(const struct loaded_picture *picture)
{
    int side = LAST_PICTURE_SIZE;
    int left = MAX(picture->width - side, 0) / 2;
    int top = MAX(picture->height - side, 0) / 2;

    for (int i = 0; i < side * side; i++) {
        int x = MIN(left + i % side, picture->width - 1);
        int y = MIN(top + i / side, picture->height - 1);
        pixels[i] = picture->pixels[y * picture->width + x];
    }
}

void last_picture_load(size_t used)
{
    const struct shot shot = roll_newest();
    const int side = READ_WIDTH;
    struct loaded_picture picture;
    size_t size;
    void *work = memory_after(used, &size);

    shows = shot.number ? SHOWS_SIGN : SHOWS_NOTHING;
    is_video = shot.is_video;
    if (!shot.number ||
        size < side * side * sizeof(fb_data) + PICTURE_WORK_SIZE)
        return;
    if (picture_load(&shot, PICTURE_ROUGH, side, side, work, size, &picture) ||
        picture_load(&shot, PICTURE_FINE, side, side, work, size, &picture)) {
        keep_middle(&picture);
        shows = SHOWS_PICTURE;
    }
}

void last_picture_pop(void)
{
    ui_anim_start(&growth, 40, 100, HZ * 2 / 5, UI_EASE_BOUNCE);
}

/* How far a circle is from the side of its square in a row */
static int side_gap(int row, int size)
{
    int radius = size / 2, down = row - radius, gap = 0;

    while (gap < radius && (radius - gap) * (radius - gap) + down * down >
                           radius * radius)
        gap++;
    return gap;
}

static void draw_pixels(struct rect r)
{
    for (int row = 0; row < r.h; row++) {
        int gap = side_gap(row, r.h);
        struct rect line = { r.x + gap, r.y + row, r.w - 2 * gap, 1 };
        struct rect before = ui_clip(line);

        ui_image(r, pixels, LAST_PICTURE_SIZE);
        ui_clip_restore(before);
    }
}

void last_picture_draw(struct rect r, int id)
{
    int percent = ui_anim_running(&growth) ? ui_anim_value(&growth) : 100;
    int size = MIN(LAST_PICTURE_SIZE * MIN(percent, 100) / 100, r.h);
    struct rect button = rect_centered(r, size, size);
    int middle_x = rect_mid_x(r), middle_y = rect_mid_y(r);

    ui_target(r, id);
    ui_circle(middle_x, middle_y, r.h / 2, ui_colors.surface);
    if (shows == SHOWS_PICTURE)
        draw_pixels(button);
    else if (shows == SHOWS_SIGN)
        ui_icon(rect_centered(r, size / 2, size / 2),
                is_video ? UI_ICON_PLAY : UI_ICON_CHECK, ui_colors.text);
    ui_ring(middle_x, middle_y, r.h / 2, 2,
            ui_is_focused(id) || ui_is_pressed(id) ? ui_colors.accent
                                                   : ui_colors.outline);
    if (ui_anim_running(&growth))
        ui_animate(r);
}
