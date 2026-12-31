/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Between the library's own files; plugins don't include this. */
#ifndef PLUGIN_UI_INTERNAL_H
#define PLUGIN_UI_INTERNAL_H

#include "ui.h"
#include "plugintexts/ui.h"

/* A target that keeps the focus while it is scrolled out of view, beyond
 * x, y. No finger finds it. */
void ui_target_out_of_view(int x, int y, int id);
bool ui_is_leaving(void);
void ui_leave_for_home(void);
/* Run the app's leave(), once */
void ui_tell_app_to_leave(enum plugin_status status);
/* The strip of ui_key_hint(): its words may depend on the focus */
void ui_hint_forget(void);
void ui_hint_redraw(void);
/* rb->do_menu() for one that nothing covers */
struct menu_item_ex;
int ui_run_menu(const struct menu_item_ex *menu, int *selected);
struct viewport *ui_menu_place(struct viewport *place);  /* of NB_SCREENS */
extern bool ui_keyboard_is_open;        /* Rockbox's, by ui_edit_text() */

/* An app has gone past one of the limits in README.md. Dev builds and the
 * simulator log it, once in a row. */
#if defined(HAVE_DEVLOG) || defined(SIMULATOR)
void ui_log_limit(const char *limit);
#else
static inline void ui_log_limit(const char *limit) { (void)limit; }
#endif

/* ---- pixels (ui_shapes.c) ---- */

/* Where a pixel's centre is, in the 1/16 pixels the shapes are worked out in */
#define PIXEL_CENTER(pixel) (UI_SUBPIXELS(pixel) + 8)

void ui_surface_init(void);
/* ui_colors and ui_metrics, without the LCD's palette (ui_theme.c) */
void ui_look_load(void);
void ui_blend_pixel(int x, int y, ui_color color, int opacity);

/* A pixel whose centre is `distance` (1/16 px) outside a shape's edge
 * (negative: inside) is covered in part within half a pixel of the edge */
static inline void ui_cover_pixel(int x, int y, int distance, ui_color color,
                                  int opacity)
{
    int sixteenths = ui_clamp(8 - distance, 0, 16);
    if (sixteenths > 0)
        ui_blend_pixel(x, y, color, sixteenths * opacity / 16);
}

/* The corners of a button so high, and of ui_segments() */
static inline int ui_button_radius(int height)
{
    return MIN(height / 2, ui_metrics.radius * 2);
}

/* A button that is filled with this colour, while it is pressed */
static inline ui_color ui_pressed_fill(ui_color fill)
{
    return ui_mix(fill, ui_colors.text, 25);
}

/* Move what the framebuffer has in `r`, less than its width and height */
void ui_move_pixels(struct rect r, int dx, int dy);

/* A canvas smaller than the panel: what is around it takes the colour that the
 * screen was cleared in last */
#if defined(HAVE_PLUGIN_CANVAS) && !defined(PLUGIN_FULL_PANEL)
#define UI_CANVAS_BORDER
#endif

#ifdef HAVE_LCD_PALETTE
/* ---- packed palette pixels (ui_bands.c, ui_palette.c) ---- */

/* Draw on something else than the framebuffer: where the screen's pixel 0, 0
 * would be, and the pixels from a row to the next (ui_shapes.c) */
void ui_surface_set(fb_data *pixels, int stride);
fb_data *ui_surface_get(int *stride);
/* Draw a part of the screen: `draw` runs for each strip of it, clipped to
 * the strip, and draws every pixel there */
void ui_compose(struct rect part, void (*draw)(struct rect strip));
void ui_band_has_picture(struct rect seen);
void ui_palette_load(void);
/* A colour is drawn with */
void ui_note_color(ui_color color);
/* Another screen comes: it may draw with other colours */
void ui_palette_new_screen(void);
/* One that was here before gets the palette that it needed then. If it draws
 * with other colours this time, ui_palette_update() sees to it as ever. */
void ui_palette_before_drawing(void (*draw)(void));
/* After drawing. true: the palette was not the one for what was drawn; it
 * now is, and the whole screen has to be drawn again */
bool ui_palette_update(void);
void ui_palette_lend(void);             /* the theme's, for Rockbox's screens;
                                         * then ui_palette_load() again */
/* A line in the UI font as the core draws it: right-to-left text, marks
 * over letters (ui_glyphs.c) */
static inline void ui_text_line(int x, int y, const char *text, ui_color color)
{
    ui_text_run(x, y, text, FONT_UI, false, color);
}

/* A shape is drawn once for each strip: skip those it isn't in */
static inline bool ui_not_in_strip(struct rect r) { return !ui_visible(r); }
static inline bool ui_row_not_in_strip(int y)
{
    return ui_not_in_strip((struct rect){ 0, y, LCD_WIDTH, 1 });
}
/* The same for what keeps its place while drawing (ui_list(), ui_wheel()):
 * the last strip always runs it */
bool ui_not_needed_in_strip(struct rect r);
#else
#define ui_not_in_strip(r) false
#define ui_row_not_in_strip(y) false
#define ui_not_needed_in_strip(r) false
static inline void ui_palette_load(void) { }
static inline void ui_note_color(ui_color color) { (void)color; }
static inline void ui_palette_new_screen(void) { }
static inline void ui_palette_before_drawing(void (*draw)(void)) { (void)draw; }
static inline bool ui_palette_update(void) { return false; }
static inline void ui_palette_lend(void) { }
#endif

/* ---- what to draw again (ui_damage.c) ---- */

#define UI_MAX_DAMAGE 4

void ui_damage_reset(void);
/* The parts to draw, and none left; the whole screen is one part */
int ui_damage_take(struct rect parts[UI_MAX_DAMAGE]);
bool ui_damage_pending(void);
bool ui_is_animating(void);             /* another frame follows by itself */
/* What the library draws again by itself, for the focus or a press. A handler
 * may have changed more than that. */
void ui_damage_add(struct rect r);
/* The app says that nothing else has changed. The count of it goes up, also
 * with every ui_redraw_rect(). */
void ui_damage_is_all(void);
unsigned ui_damage_times_said(void);

/* ---- keeping the display on (ui_screen.c) ---- */

/* One of Rockbox's own screens opens, which may be left open: the user's
 * times count there */
void ui_keep_awake_pause(bool paused);
/* The backlight's thread: a key woke the display. The key itself may never
 * arrive. */
void ui_key_woke_display(void);

/* Is all of the screen as it should be, after drawing parts (ui_check.c)? */
#if defined(SIMULATOR) && !defined(HAVE_LCD_PALETTE)
void ui_check_frame(void (*draw_part)(struct rect part));
#else
static inline void ui_check_frame(void (*draw_part)(struct rect part))
{
    (void)draw_part;
}
#endif

/* ---- a list that moves with the panel's own scroll (ui_list.c) ---- */

#ifdef HAVE_PLUGIN_VSCROLL
/* `moving` has to be drawn elsewhere. true: it is a list, whose rows have been
 * moved; what comes in is damaged. */
bool ui_list_move(struct rect moving);
/* While an app draws: what it puts beside or over a list would move along, so
 * that list is drawn whole */
void ui_list_watch(bool on);
void ui_list_note_drawing(struct rect r);
#else
#define ui_list_watch(on) do { } while (0)
#define ui_list_note_drawing(...) do { } while (0)
#endif

/* ---- while the player is locked (ui_lock.c) ---- */

#ifdef HAVE_KEYLOCK_SCREEN_OFF
void ui_lock_init(void);
bool ui_lock_look(void);                /* has it been locked or unlocked? */
bool ui_is_paused(void);                /* the present screen, by that */
/* The next tick comes a whole period from now (ui_screen.c) */
void ui_ticks_from_now(void);
#else
static inline void ui_lock_init(void) { }
static inline bool ui_lock_look(void) { return false; }
static inline bool ui_is_paused(void) { return false; }
#endif

/* ---- while the display is off (ui_dark.c) ---- */

/* The display itself, not only its light. Nothing is to be drawn then */
#ifdef HAVE_LCD_ENABLE
void ui_dark_init(void);
void ui_dark_exit(void);
bool ui_is_dark(void);
/* Drawing is left out: before the light comes back the loop is woken, and has
 * a moment to draw the screen */
void ui_dark_draw_later(void);
bool ui_dark_drawing_is_late(void);     /* since then, not drawn yet */
void ui_dark_drawn(void);
#else
static inline void ui_dark_init(void) { }
static inline void ui_dark_exit(void) { }
static inline bool ui_is_dark(void) { return false; }
static inline void ui_dark_draw_later(void) { }
static inline bool ui_dark_drawing_is_late(void) { return false; }
static inline void ui_dark_drawn(void) { }
#endif

/* ---- targets and the focus (ui_targets.c) ---- */

/* What can be seen can be tapped: a draw of a part of the screen leaves the
 * targets elsewhere as they are, also when draw() skips what isn't in the
 * part. */
void ui_targets_forget(void);           /* another screen: none is left */
void ui_targets_begin(void);            /* a draw starts */
void ui_targets_drawn(struct rect part);/* the part is drawn: what was there
                                         * and hasn't come again is gone */
void ui_targets_move(struct rect r, int dx, int dy);    /* with the pixels */
void ui_targets_end(void);              /* all is drawn: check the focus */
int ui_target_at(int x, int y);
bool ui_has_targets(void);              /* of the app's own */
void ui_set_pressed(int id);            /* 0: none */
int ui_pressed(void);
bool ui_focus_shown(void);
void ui_show_focus(bool show);
bool ui_move_focus(enum ui_event_type direction, bool wrap);

/* ---- input (ui_input.c) ---- */

/* Events the loop handles itself, beside the public ones */
enum {
    UI_INTERNAL_HOME = 100,
    UI_INTERNAL_NOW_PLAYING,
    UI_INTERNAL_SELECT_DOWN,
    UI_INTERNAL_TOUCH_LONG,
};

enum ui_input_result { UI_INPUT_NONE, UI_INPUT_EVENT, UI_INPUT_USB };

void ui_input_init(void);
void ui_input_exit(void);
void ui_input_after_core_screen(void);
/* Wait `timeout` ticks (-1: for ever) for an event */
enum ui_input_result ui_input_get(struct ui_event *event, int timeout);

/* ---- text (ui_text.c) ---- */

/* The length of the first line of `text` broken to `width`: up to a newline
 * or a space, or within a word that is longer than the line */
int ui_line_length(const char *text, int width);
/* ui_order_from_right() in a language that needs it, else NULL: so it is only
 * in apps with texts */
extern const char *(*ui_order_line)(const char *line);

/* ---- which texts don't fit (ui_fit_log.c), in simulators ---- */

#ifdef SIMULATOR
void ui_fit_screen(bool is_other);      /* a draw starts */
void ui_fit_covered(struct rect r);     /* what was drawn there is gone */
void ui_fit_line(struct rect r, const char *text, enum ui_align align);
/* `left` of a wrapped text had no room */
void ui_fit_lines_left(struct rect r, const char *text, const char *left);
#else
#define ui_fit_screen(is_other) do { } while (0)
#define ui_fit_covered(r) do { } while (0)
#define ui_fit_line(r, text, align) do { } while (0)
#define ui_fit_lines_left(r, text, left) do { } while (0)
#endif

/* ---- speech (ui_speech.c); called only `if (UI_SPEECH)` ---- */

/* While the screen is drawn to be read, the drawing functions give their text
 * to ui_speech_text(), which is true, and draw nothing. */

/* What a widget shows without text, such as "on" */
void ui_speech_value(struct rect r, const char *text);
/* The bottom row: said where nothing has the focus, and Select and Right are
 * all there is */
void ui_speech_hint(const char *select, const char *right);
void ui_speech_icon(struct rect r, enum ui_icon icon);
/* ui_say() for a text as it is on the screen */
void ui_speech_say_shown(const char *text);
/* A title, said when the screen opens. true: don't give it as text too */
bool ui_speech_heading(const char *text);
void ui_speech_target(struct rect r, int id);
struct rect ui_speech_area(void);       /* what is read: visible, for the app */
/* Before the new screen's enter() */
void ui_speech_screen_changes(void);
/* Look for something new to say once the screen is drawn. `settle`: not
 * before the key that is held has stopped. */
void ui_speech_screen_opened(void);
void ui_speech_repeat(void);            /* the focus again: a menu was up */
/* false in a menu that opens before its screen, or without one, and over a
 * picture without a text or a name: there is nothing to say */
bool ui_speech_can_say_screen(void);
void ui_speech_say_screen(void);
void ui_speech_key(void);               /* ends what is being said */
void ui_speech_run(void);               /* in the loop */
int ui_speech_wait(void);               /* ticks to the next run; -1: none */

/* Text as clips (ui_speech_words.c) */
unsigned ui_speech_hash(const char *text);
void ui_speak(const char *text, bool of_day);
void ui_speak_now(const char *text);
/* A text as it is on the screen, such as a menu's entry. It is spelled if its
 * English isn't known: its words may be English ones too, and mean something
 * else. */
void ui_speak_shown_now(const char *text);
void ui_speak_cut(void);
void ui_speak_next(void);
int ui_speak_wait(void);

/* ---- texts to be spoken (ui_texts.c) ---- */

/* Rockbox's own text, as a mark in a text for its clip: right in any language,
 * and with any voice. The last 32 stay valid. */
const char *ui_speech_id(int id);
/* The English of a text that ui_tr() gave, or that mark. NULL: ui_tr() didn't
 * give it, as it is, for the screen. */
const char *ui_spoken_text(const char *text);

/* ---- the texts of the app (ui_texts.c) ---- */

bool ui_texts_are_translated(void);

/* For tests of another language: "text" and "cut", for one that has no room,
 * once for each text on the screen. Those that are in the plugin as they are
 * haven't been translated. */
#if defined(HAVE_DEVLOG) || defined(SIMULATOR)
#define UI_LOG_TEXTS
#define UI_LOG_MEMORY 512               /* bytes */
extern uint16_t *ui_log_seen;           /* NULL: nothing to log */
void ui_log_text(const char *what, const char *text);
#else
#define ui_log_text(what, text) do { } while (0)
#endif

/* A menu's strings, as the core is to draw them. Uses ui_scratch(). */
void ui_order_entries(const char **ordered, const char *const *strings,
                      int count);

/* By content: the same buffer may have another text now */
static inline unsigned ui_text_hash(const char *text)
{
    unsigned hash = 2166136261u ^ ui_metrics.text;

    while (*text)
        hash = (hash ^ (unsigned char)*text++) * 16777619u;
    return hash;
}

/* A line in the UI font, narrower: `percent` of its width */
void ui_text_line_narrow(int x, int y, const char *text, int percent,
                         ui_color color);

/* ---- the loop (ui_screen.c) ---- */

/* The screen's draw() with nothing drawn: for speech, and for the targets
 * while the display is off */
void ui_draw_unseen(void);

void ui_leave_for_usb(void);
bool ui_app_uses_volume_key(int step);
bool ui_app_leaves_before_usb(void);
void ui_blank_next(void);               /* a screen of Rockbox's own was up */
void ui_toast_draw(void);
struct rect ui_toast_area(void);        /* empty: none is shown */
int ui_toast_ticks_left(void);          /* -1: none */

/* The target, or -1 on a screen that is private */
int ui_loggable(int target);

#endif
