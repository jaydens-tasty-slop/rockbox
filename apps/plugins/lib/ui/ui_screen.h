/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An app is a stack of screens. ui_run() owns the loop: it reads keys, touch
 * and game controllers, redraws what changed, sleeps when nothing moves, and
 * handles Back, Home, Now Playing, USB and the backlight the same way in
 * every app.
 *
 * A screen draws its whole state and reacts to events. It never blocks and
 * never updates the LCD itself. */
#ifndef PLUGIN_UI_SCREEN_H
#define PLUGIN_UI_SCREEN_H

#include "ui_rect.h"
#include "ui_texts.h"

enum ui_event_type {
    /* A target was tapped, or Select was pressed with the focus on it. This
     * is the event most screens need, and it is the same on every player. */
    UI_ACTIVATE,
    UI_ACTIVATE_LONG,           /* held: a finger 0.4 s, Select 0.7 s */

    /* Keys, first offered to the screen. What it leaves unused moves the
     * focus (the direction keys), activates it (Select) or goes back (Left,
     * with nothing further left; Right in a language read from the right).
     * `repeat` counts up while held. */
    UI_KEY_UP, UI_KEY_DOWN, UI_KEY_LEFT, UI_KEY_RIGHT,
    UI_KEY_SELECT, UI_KEY_SELECT_LONG, UI_KEY_MENU,
    UI_KEY_BACK,                /* unused: leaves the screen */
    UI_KEY_A, UI_KEY_B,         /* pressed, with game_keys; unused: nothing */

    /* A finger. DOWN comes for every touch (`target` says what it landed
     * on), DRAG once it moves, UP when it lifts after a drag or a hold. A
     * touch that stays put ends in UI_ACTIVATE on a target and in
     * UI_TOUCH_TAP elsewhere. */
    UI_TOUCH_DOWN, UI_TOUCH_DRAG, UI_TOUCH_UP, UI_TOUCH_TAP,
};

struct ui_event {
    enum ui_event_type type;
    int target;                 /* UI_ACTIVATE*, UI_TOUCH_DOWN: an id given to
                                 * ui_target(), or 0 */
    int repeat;                 /* UI_KEY_*: 0 for the press, then 1, 2... */
    int x, y;                   /* UI_TOUCH_*, and UI_ACTIVATE* by touch */
    int start_x, start_y;       /* where the finger landed */
    int velocity_x, velocity_y; /* UI_TOUCH_UP: pixels a second */
    bool from_edge;             /* UI_TOUCH_UP: the drag was for Back, Home or
                                 * Now Playing, though it didn't get there */
};

/* A finger was swiped sideways, or a page dragged far enough to be let go:
 * 1 to the left, for what comes next; -1 to the right, for what was before;
 * 0: neither. Only on UI_TOUCH_UP. The same way for all apps: a sixth of the
 * screen's width, or half that in a quick flick. */
#ifdef HAVE_TOUCHSCREEN
int ui_swipe(const struct ui_event *event);
#else
static inline int ui_swipe(const struct ui_event *event)
{
    (void)event;
    return 0;
}
#endif

/* Right goes on or opens a row, and Left goes back; in a language read from the
 * right it is the other way round. For keys that don't move something that
 * way. */
enum ui_event_type ui_onward_key(void);
enum ui_event_type ui_backward_key(void);
/* That key was pressed, and isn't held, on a player without a touchscreen: it
 * does what the bottom row says at its end */
bool ui_is_onward_press(const struct ui_event *event);

enum { UI_BACK_EDGE = 12 };

struct ui_screen {
    const char *name;                           /* in the dev log */
    void (*enter)(void);                        /* pushed, or uncovered */
    void (*draw)(void);
    bool (*event)(const struct ui_event *event);/* true: it was used */
    /* true: a finger that starts there drags something of the screen's, even
     * from the left edge, where it would go back. Leave it the UI_BACK_EDGE
     * nearest pixels, or a board as wide as the screen has no way back.
     * Optional. */
    bool (*owns_drag)(int x, int y);
    /* A simulation or a live reading: called `tick_hz` times a second while
     * the screen shows; calls ui_redraw() or ui_redraw_rect() for what
     * changed. Plain animation doesn't need it (ui_anim.h). A rate that
     * comes and goes (a stopwatch, only while it runs) starts at 0 here:
     * ui_set_tick_rate(). */
    void (*tick)(void);
    int tick_hz;
    /* A keypad or a board: Left and Right wrap around the row, and Left held
     * for a second goes back, which an app says as it opens with one.
     * Elsewhere Left goes back once nothing is further left. */
    bool grid;
    /* Up and Left can be down together: Up+Left isn't Home here, and neither
     * key waits for the other. For what is played in real time. */
    bool diagonals;
    /* A game with two buttons of its own, UI_KEY_A and UI_KEY_B: a game
     * controller's, and on players that have both keys (YP4, M7) Menu is A
     * and Back is B. Held, B isn't Home there, and the centre held gives
     * UI_KEY_BACK: pause, or ask to leave. */
    bool game_keys;
#ifdef HAVE_KEYLOCK_SCREEN_OFF
    /* Set by UI_PAUSES_LOCKED(). The player can be locked with its screen out
     * (Power's tap): no key or touch comes then, and everything else goes on. A game
     * that is played against time pauses: asked as the lock begins, true
     * stops tick() until it ends (ui_always, for one that always does). Then
     * resumed(), optional, is told how many ticks have passed: a time that
     * the game keeps itself has to move on by them. */
    bool (*pauses_locked)(void);
    void (*resumed)(long ticks);
#endif

    /* Rows of the framebuffer, as wide as the screen, that something else
     * writes, such as a camera: the library neither draws nor sends them,
     * whatever draw() does there. Empty: none now. When it stops being
     * empty the rows aren't cleared. Optional. */
    struct rect (*lent_rows)(void);
    bool keep_awake;                            /* backlight, no power-off */
    bool is_private;        /* a password is typed: the dev log doesn't say
                             * which targets */
};

struct ui_app {
    const char *name;                           /* in the dev log */
    const struct ui_screen *first;
    /* The app's texts, for ui_tr(). NULL: it has none, and the library's own
     * are English too. */
    const struct ui_text_table *texts;
    /* Something of the app's runs whatever is on screen (a sound, a timer):
     * called at least `poll_hz` times a second (ui_set_poll_rate()
     * changes it). Optional. */
    void (*poll)(void);
    int poll_hz;
    /* The app is leaving: save. `status` is what ui_run() will return:
     * PLUGIN_GOTO_WPS for Now Playing, PLUGIN_GOTO_ROOT for Home, else
     * PLUGIN_OK. With PLUGIN_USB_CONNECTED the card is about to go, and with
     * PLUGIN_POWEROFF the player: save, close files, show nothing.
     * PLUGIN_POWEROFF can come while a menu, a question or the keyboard is
     * open: save what was true before its answer. Optional. */
    void (*leave)(enum plugin_status status);
    /* Before the app leaves for Home, Now Playing or by Quit: ask here if
     * something would be lost, with ui_confirm(). false: it stays. Back is
     * the screen's own to ask (UI_KEY_BACK), and USB and switching off don't
     * wait for an answer. Optional: an app that saves by itself needs none. */
    bool (*may_leave)(void);
    /* The app uses the plugin buffer: ui_plugin_memory(), or without `texts`
     * rb->plugin_get_buffer(). Otherwise the Now Playing sheet
     * borrows it to move smoothly. */
    bool uses_plugin_buffer;
    /* The Now Playing sheet stays shut: the app has the memory that music
     * needs */
    bool without_now_playing;
    /* The app runs in the memory that USB needs, as an overlay does: with
     * USB it only leaves, with PLUGIN_USB_CONNECTED. Who started it gives the
     * memory back and then the card: ui_give_card_to_usb(), or without this
     * library rb->default_event_handler(SYS_USB_CONNECTED). */
    bool leaves_before_usb;
    /* The app sets the backlight itself: screens' keep_awake then only keeps
     * the player from switching off */
    bool own_backlight;
    /* A volume key was pressed (1: up, -1: down). true: the app used it, as a
     * camera's shutter; false, or no function: it changes the volume. */
    bool (*volume_key)(int step);
};

/* Run the app until it leaves. plugin_start() returns this value. */
enum plugin_status ui_run(const struct ui_app *app);
/* It left before USB and the card is still to give: not if one of Rockbox's
 * menus was open, which gave it */
bool ui_usb_unanswered(void);

void ui_push(const struct ui_screen *screen);
void ui_replace(const struct ui_screen *screen);
void ui_pop(void);                              /* the last one: leaves */
void ui_quit(void);
/* The user went on from a program that this one started: PLUGIN_GOTO_ROOT,
 * PLUGIN_USB_CONNECTED... */
void ui_quit_to(enum plugin_status status);
const struct ui_screen *ui_current(void);
/* Is it the current one, or under it? */
bool ui_is_open(const struct ui_screen *screen);
/* The last in a struct ui_screen, without a comma: its pauses_locked and
 * resumed (or NULL); nothing on a player without such a lock */
#ifdef HAVE_KEYLOCK_SCREEN_OFF
#define UI_PAUSES_LOCKED(when, after) .pauses_locked = when, .resumed = after
bool ui_always(void);                           /* true */
#else
#define UI_PAUSES_LOCKED(when, after)
#endif

/* The present screen's ticks a second, until another shows; and the app's
 * polls. 0: none. */
void ui_set_tick_rate(int per_second);
void ui_set_poll_rate(int per_second);

/* For an app that is looked at for long without a key (a book): in all its
 * screens the display stays on, and the player too, until `ticks` after the
 * last key or touch. Then the user's own times count, so that a player put
 * down doesn't run empty. 0: only in screens with keep_awake. */
void ui_keep_awake(int ticks);

/* Another program, an overlay with a library of its own, takes over the
 * screen and the keys, and may use the memory of this one until it returns.
 * In between the core knows nothing of this app that it could call or read:
 * the library takes out what it has there, the app its own. */
void ui_step_aside(void);
void ui_step_back(void);
/* That program returned PLUGIN_USB_CONNECTED, and its memory is given back.
 * This app leaves too. */
void ui_give_card_to_usb(void);

/* Ask for the screen, or a part of it, to be drawn again. Only the parts
 * asked for are drawn and sent to the LCD. After a used event the whole
 * screen is redrawn unless the handler asked for parts. */
void ui_redraw(void);
void ui_redraw_rect(struct rect r);
/* What is on the screen in `r` moves by dx, dy: a map is dragged. Only the
 * edges that come into view are drawn. Call it before the state that draw()
 * shows has moved, for what waits to be drawn is drawn first, and never from
 * draw(). */
void ui_scroll_rect(struct rect r, int dx, int dy);
/* Draw what has changed at once, from within long work in tick() or event()
 * (never from draw()). The screen's draw() shows the progress. */
void ui_draw_now(void);
/* After long work: drops the presses made during it. What the system sent
 * meanwhile, such as USB, is still handled. */
void ui_forget_presses(void);
/* During long work, asked now and then (it doesn't yield): should it end?
 *
 * ui_interrupted(): a key was pressed or a finger landed. What was down when
 * the work began doesn't count, nor its release, nor the volume keys, which
 * do their work.
 * ui_wants_away(): the user wants to leave, or something waits that
 * `leads_away` says so of.
 * ui_system_interrupted(): for work that looks at the keys itself; the
 * presses made during it are dropped.
 *
 * All of them are true for USB and for switching off, which wait until the
 * work has ended: they are handled by ui_forget_presses() or once the app's
 * handler returns. The battery's level and the like are handled at once and
 * don't end the work. Presses come to the screen afterwards as usual, of many
 * only the last ones, unless ui_forget_presses() drops them. The answer stays
 * true until then, so every level of the work may ask. */
bool ui_interrupted(void);
bool ui_wants_away(bool (*leads_away)(const struct ui_event *event));
bool ui_system_interrupted(void);
/* After such work, instead of ui_forget_presses(), where Back only ends it:
 * Home, Now playing and USB do what they always do; other presses are
 * dropped. Call it when the screen can be drawn again. */
void ui_go_where_asked(void);

/* The CPU's full speed, for long work. Each `true` needs its `false`. */
static inline void ui_boost_cpu(bool on)
{
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(on);
#else
    (void)on;
#endif
}

/* The area for content: the screen less margins and the part at the bottom
 * that rounded corners (ui_corners.h) or the Home swipe take */
struct rect ui_screen_area(void);

/* Register r as something to tap or focus, while drawing. ids start at 1 and
 * need only differ within the screen. Small targets are widened to a
 * finger's size. The widgets call it themselves. What a draw of a part of the
 * screen leaves alone stays a target where it was, so this may be skipped
 * with the drawing when ui_visible() says that none of it is in the part. */
void ui_target(struct rect r, int id);
bool ui_is_pressed(int id);
/* The focus shows on players with keys, and on touch players once a game
 * controller's direction keys are used */
bool ui_is_focused(int id);
void ui_set_focus(int id);
/* The same in a handler that changes nothing else: only the two targets are
 * drawn again, not the whole screen */
void ui_set_focus_only(int id);
int ui_focus(void);
/* Is there a target to move to in that direction (UI_KEY_UP...)? */
bool ui_focus_can_move(enum ui_event_type direction);

/* Memory for a handler's work, about 2 KB: whatever is drawn, a toast too,
 * writes over it. */
void *ui_scratch(size_t *size);

/* One line per thing that happened, for the simulator and hardware tests:
 * the dev build's log, the simulator's output, nothing in a normal build. */
#if defined(HAVE_DEVLOG)
#define ui_log(...) rb->dev_msg("app", __VA_ARGS__)
#elif defined(SIMULATOR)
#define ui_log(...) \
    do { rb->debugf("app: "); rb->debugf(__VA_ARGS__); rb->debugf("\n"); } while (0)
#else
/* doesn't exist and is never called: what is logged counts as used by it */
void ui_log_nowhere(const char *format, ...);
#define ui_log(...) do { if (0) ui_log_nowhere(__VA_ARGS__); } while (0)
#endif

#endif
