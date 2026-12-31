/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The parts of the library that the loop of the screens calls and that do
 * nothing here */
#ifndef TEST_REDRAW_LIBRARY_H
#define TEST_REDRAW_LIBRARY_H

void ui_forget_presses(void) {}
const char *ui_tr(int id) { (void)id; return ""; }
void ui_fill(struct rect r, ui_color color) { (void)r; (void)color; }
void ui_fill_round(struct rect r, int radius, ui_color color)
{
    (void)radius;
    ui_fill(r, color);
}
struct rect ui_clip(struct rect r) { return r; }
void ui_clip_restore(struct rect r) { (void)r; }
void ui_move_pixels(struct rect r, int dx, int dy)
{
    (void)r; (void)dx; (void)dy;
}
void ui_text(struct rect r, const char *text, ui_color color,
             enum ui_align align)
{
    (void)r; (void)text; (void)color; (void)align;
}
int ui_text_width(const char *text) { (void)text; return 0; }
int ui_text_least_width(const char *text) { (void)text; return 0; }
void ui_icon(struct rect r, enum ui_icon icon, ui_color color)
{
    (void)r; (void)icon; (void)color;
}
void ui_hint_forget(void) {}
void ui_hint_redraw(void) {}
void ui_theme_load(void) {}
void ui_surface_init(void) {}
void ui_input_init(void) {}
void ui_input_exit(void) {}
void ui_input_after_core_screen(void) {}
void ui_toast(const char *text) { (void)text; }
void ui_toast_draw(void) {}
int ui_toast_ticks_left(void) { return -1; }
struct rect ui_toast_area(void) { return (struct rect){ 0 }; }
void backlight_ignore_timeout(void) {}
void backlight_use_settings(void) {}

#endif
