/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Simulators started with UI_CHECK=1 compare every frame that was drawn in
 * parts with the whole screen drawn anew. A difference is something that
 * changed and wasn't asked for with ui_redraw_rect(). */
#include "ui_internal.h"

static fb_data shown[LCD_HEIGHT][LCD_WIDTH];

/* Where the framebuffer differs from what was shown */
static struct rect find_old(const fb_data *pixels, int stride)
{
    struct rect old = { 0, 0, 0, 0 };

    for (int y = 0; y < LCD_HEIGHT; y++)
        for (int x = 0; x < LCD_WIDTH; x++)
            if (pixels[y * stride + x] != shown[y][x]) {
                struct rect pixel = { x, y, 1, 1 };
                old = rect_is_empty(old) ? pixel : rect_union(old, pixel);
            }
    return old;
}

void ui_check_frame(void (*draw_part)(struct rect part))
{
    static int wanted = -1;
    struct frame_buffer_t *buffer;
    struct rect old;

    if (wanted < 0)
        wanted = getenv("UI_CHECK") != NULL;
    if (!wanted)
        return;
    buffer = rb->lcd_set_viewport(NULL)->buffer;
    for (int y = 0; y < LCD_HEIGHT; y++)
        memcpy(shown[y], buffer->fb_ptr + y * buffer->stride,
               sizeof(shown[y]));
    draw_part((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT });
    old = find_old(buffer->fb_ptr, buffer->stride);
    if (!rect_is_empty(old))
        ui_log("old picture on %s: %d,%d %dx%d", ui_current()->name, old.x,
               old.y, old.w, old.h);
    for (int y = 0; y < LCD_HEIGHT; y++)
        memcpy(buffer->fb_ptr + y * buffer->stride, shown[y],
               sizeof(shown[y]));
}
