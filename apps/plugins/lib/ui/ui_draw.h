/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Anti-aliased drawing. The only code that writes the framebuffer, so
 * plugins work whatever a player's pixels are. Drawing outside the clip is
 * skipped; ui_run() sets the clip to the part of the screen being redrawn.
 * A game that doesn't use ui_run() draws with ui_draw_once(). */
#ifndef PLUGIN_UI_DRAW_H
#define PLUGIN_UI_DRAW_H

#include "ui_rect.h"
#include "ui_theme.h"

/* Left and right change places in a language read from the right:
 * ui_mirror.h */
enum ui_align { UI_LEFT, UI_CENTER, UI_RIGHT };
/* Where something `width` wide begins in r */
int ui_aligned(struct rect r, int width, enum ui_align align);

/* For rb->lcd_set_foreground(), to draw outside of a screen's draw() */
unsigned ui_native_color(ui_color color);

/* Shapes. `opacity` is 0..255 in the _alpha variants. */
void ui_fill(struct rect r, ui_color color);
void ui_fill_alpha(struct rect r, ui_color color, int opacity);
void ui_fill_round(struct rect r, int radius, ui_color color);
void ui_outline_round(struct rect r, int radius, int thickness, ui_color color);
void ui_circle(int center_x, int center_y, int radius, ui_color color);
void ui_circle_alpha(int center_x, int center_y, int radius, ui_color color,
                     int opacity);
void ui_ring(int center_x, int center_y, int radius, int thickness,
             ui_color color);
/* Part of a ring, clockwise from 12 o'clock, in degrees */
void ui_arc(int center_x, int center_y, int radius, int thickness,
            int start_degrees, int end_degrees, ui_color color);
void ui_line(int x0, int y0, int x1, int y1, int thickness, ui_color color);

/* Smooth movement needs positions between pixels: these take sixteenths of a
 * pixel. UI_SUBPIXELS(3) is 3 px. */
#define UI_SUBPIXELS(pixels) ((pixels) * 16)
void ui_circle_sub(int center_x, int center_y, int radius, ui_color color,
                   int opacity);
void ui_line_sub(int x0, int y0, int x1, int y1, int thickness,
                 ui_color color, int opacity);

/* Text in the UI font, one line, centred vertically in r. Text that does not
 * fit is cut at a whole character with an ellipsis. */
void ui_text(struct rect r, const char *text, ui_color color,
             enum ui_align align);
int ui_text_width(const char *text);
/* How narrow ui_text() can draw it at most */
int ui_text_least_width(const char *text);
/* Text broken at spaces over the lines that fit in r, from its top. Returns
 * the height used. ui_text_wrapped_height() measures without drawing. */
int ui_text_wrapped(struct rect r, const char *text, ui_color color,
                    enum ui_align align);
int ui_text_wrapped_height(int width, const char *text);
/* As high as ui_text_wrapped() can make it: a large font gets narrower */
int ui_text_wrapped_least_height(int width, const char *text);
/* Not on the screen but in memory, width * rows pixels: a line of text, white
 * on black, from its row `top` on. To enlarge it, for example. */
void ui_text_picture(fb_data *pixels, int width, int rows, const char *text,
                     int top);

/* A run of text in a font of the app's (rb->font_load(); measure it with
 * rb->font_get_width()), its top left at x, y: for pages that mix fonts.
 * `slanted` leans it, for italics. No cutting. Hebrew and Arabic come out
 * right within a run, so give it as much of a line as has one style. */
void ui_text_run(int x, int y, const char *text, int font, bool slanted,
                 ui_color color);

/* Large numerals drawn as strokes at any height: 0-9 : . , - + % / and
 * space; smooth at sizes no font on the card has. */
void ui_digits(struct rect r, const char *digits, ui_color color,
               enum ui_align align);
int ui_digits_width(int height, const char *digits);
/* Digits drawn in r have changed: draw only those that differ again */
void ui_redraw_digits(struct rect r, const char *before, const char *after,
                      enum ui_align align);
/* The tallest height (at most max_height) at which digits fit in width */
int ui_digits_fit(int width, int max_height, const char *digits);

/* Icons drawn as strokes, sharp at any size, centred in r */
enum ui_icon {
    UI_ICON_NONE, UI_ICON_BACK, UI_ICON_FORWARD, UI_ICON_UP, UI_ICON_DOWN,
    UI_ICON_MORE, UI_ICON_PLUS, UI_ICON_MINUS, UI_ICON_CLOSE, UI_ICON_CHECK,
    UI_ICON_PLAY, UI_ICON_PAUSE, UI_ICON_STOP, UI_ICON_RECORD,
    UI_ICON_PREVIOUS, UI_ICON_NEXT, UI_ICON_SEARCH, UI_ICON_TRASH,
    UI_ICON_EDIT, UI_ICON_UNDO, UI_ICON_SETTINGS, UI_ICON_FOLDER,
    UI_ICON_FILE, UI_ICON_BOOKMARK, UI_ICON_STAR, UI_ICON_LOCK,
    UI_ICON_BELL, UI_ICON_CLOCK, UI_ICON_NOTE, UI_ICON_LIGHT,
    UI_ICON_BLUETOOTH,
    UI_ICON_COUNT
};
void ui_icon(struct rect r, enum ui_icon icon, ui_color color);

/* A plugin's own strokes in a 100 x 100 box scaled into r, for artwork that
 * is not one of the icons */
struct ui_stroke { signed char x0, y0, x1, y1; };
void ui_strokes(struct rect r, const struct ui_stroke *strokes, int count,
                int thickness, ui_color color);

/* An image in the player's native pixels (`stride` pixels per line). A
 * player with a palette mixes its colours from the palette's. */
void ui_image(struct rect r, const fb_data *pixels, int stride);

#ifndef HAVE_LCD_PALETTE
/* The look of a player with a palette on the others, for a picture that is
 * nicer so: what has been drawn in r gets 16 colours and a mix of those, in
 * a pattern that stays in place on the screen. The colours are chosen from
 * the app's as ui_use_colors() does it there. */
void ui_dither_colors(const ui_color *colors, int count);
void ui_dither(struct rect r);
#endif

/* For shapes of a plugin's own, quicker than a call for each pixel. This is
 * a piece of a row from x, y on: how much of each pixel is covered, 0..255 */
void ui_cover_row(int x, int y, const unsigned char *covered, int count,
                  ui_color color);
/* To draw an image straight on the screen: where its pixel 0, 0 is, and how
 * many pixels further the next row. Only what is in both r and the clip may
 * be written, and only until the clip changes. */
fb_data *ui_image_pixels(struct rect r, int *stride);
struct rect ui_clip_get(void);

/* Limit drawing to r within the current clip; returns the clip to give back
 * to ui_clip_restore() */
struct rect ui_clip(struct rect r);
void ui_clip_restore(struct rect previous);
/* false: nothing in r would be seen, so skip the work of drawing it */
bool ui_visible(struct rect r);

/* Draw outside ui_run(), in the look of now: a button in a game that draws
 * its own screen. draw() draws every pixel of `part`; it may run several
 * times, each for another part of r. The LCD's palette stays the game's.
 * rb->lcd_update_rect() is the caller's. */
void ui_draw_once(struct rect r, void (*draw)(struct rect part));

/* With few colours (README.md) screens are drawn in strips of 24 rows. A
 * plugin that is short of memory puts UI_STRIP_ROWS(12); in one of its files:
 * 5.6 KB less where the screen is 240 wide, and slower screens. */
#ifdef HAVE_LCD_PALETTE
extern fb_data ui_band[];
extern const int ui_band_pixels;
#define UI_STRIP_ROWS(rows) \
    fb_data ui_band[LCD_WIDTH * (rows)]; \
    const int ui_band_pixels = LCD_WIDTH * (rows)
#else
#define UI_STRIP_ROWS(rows) extern int ui_no_strips
#endif

#endif
