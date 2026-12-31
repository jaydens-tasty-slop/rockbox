/***************************************************************************
 * Crisp Game Lib Portable for Rockbox: machine-dependent backend, native
 * menus and game loop.  Library and games: MIT, (c) 2022 ABA Games
 * (https://github.com/abagames/crisp-game-lib-portable, see ../LICENSE).
 * Rockbox port: MIT-compatible, same terms.
 *
 * The game view (up to 200x150) is scaled to fit the LCD and centred on it.
 * The library draws rectangles in game units, so fractional scales stay
 * clean. The picture is kept in the plugin buffer, a byte for each game
 * unit: a colour of the library's. It is enlarged on its way to the LCD. A
 * view larger than the LCD is kept as it shows, as a line thinner than a
 * pixel must not get lost.
 ***************************************************************************/
#include "plugin.h"
#include "../../lib/playback_control.h"
#include "../../lib/helper.h"
#include "../../lib/hint_strip.h"
#include "../../lib/licenses.h"
#include "../../lib/plugin_fpu.h"
#ifdef HAVE_ONSCREEN_PAD
#include "../../lib/pad_game.h"
#endif
#include "../lib/cglp.h"
#include "../lib/machineDependent.h"
#include "../lib/sound.h"
#include "../lib/menu.h"
#include "cgl_audio.h"
#include "cgl_touch.h"

#ifndef HAVE_ONSCREEN_PAD
#if CONFIG_KEYPAD != YP3_PAD
#error "cgl is written for the YP3 keypad"
#endif

#define BTN_UP     BUTTON_UP
#define BTN_DOWN   BUTTON_DOWN
#define BTN_LEFT   BUTTON_LEFT
#define BTN_RIGHT  BUTTON_RIGHT
#define BTN_ACTION BUTTON_SELECT

#ifdef TS17_LARK
/* The TS17's ring and centre share one ladder, so SELECT+UP can't be
 * pressed: a tap of on/off opens the menu. */
#define PAUSE_TICKS 0
#define PAUSE_HELD(b) ((b) & BUTTON_POWER)
#else
/* SELECT+UP held this long opens the menu: time, not frames, so a game
 * that runs below 60 fps does not need a longer hold. */
#define PAUSE_TICKS (HZ / 2)
#define PAUSE_HELD(b) (((b) & BTN_ACTION) && ((b) & BTN_UP))
#endif
#endif /* !HAVE_ONSCREEN_PAD */

#define CGL_LAUNCHER PLUGIN_GAMES_DIR "/cgl.rock"

/* ---------------------------------------------------------------- view */

static unsigned char *view_fb; /* the picture, view_fw x view_fh, indexes of
                                * colorRgbs */
static int view_fw, view_fh;
static unsigned int view_fscale; /* 16.16 of its pixels per game unit, <= 1 */
static int view_w, view_h;   /* game units */
static int view_pw, view_ph; /* pixels on the LCD */
static int view_ox, view_oy;
static unsigned char view_column[LCD_WIDTH]; /* the picture's at a pixel */
static unsigned int view_scale; /* 16.16 pixels per game unit */
static uint32_t view_sums[LCD_HEIGHT]; /* of the picture's lines on the LCD */
static bool view_stale;      /* the LCD shows something else */

/* The library draws only in the colours of its table. */
static int color_index(unsigned char r, unsigned char g, unsigned char b)
{
    int i = COLOR_COUNT - 1;
    while (i > 0 && (colorRgbs[i].r != r || colorRgbs[i].g != g ||
                     colorRgbs[i].b != b))
        i--;
    return i;
}

/* Fill a rectangle given in game units (clipped to the view). */
static void fill(int x, int y, int w, int h, int color)
{
    int x1 = x + w, y1 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > view_w) x1 = view_w;
    if (y1 > view_h) y1 = view_h;
    if (x >= x1 || y >= y1)
        return;
    int px0 = (x * view_fscale) >> 16, px1 = (x1 * view_fscale) >> 16;
    int py0 = (y * view_fscale) >> 16, py1 = (y1 * view_fscale) >> 16;
    if (px1 <= px0) px1 = px0 + 1;
    if (py1 <= py0) py1 = py0 + 1;
    if (px1 > view_fw) px1 = view_fw;
    if (py1 > view_fh) py1 = view_fh;
    for (int py = py0; py < py1; py++)
        rb->memset(view_fb + py * view_fw + px0, color, px1 - px0);
}

/* Where the picture's column or row i ends on the LCD */
static int shown_end(int i)
{
    if (view_fscale == view_scale)
        return i + 1;
    return ((i + 1) * view_scale) >> 16;
}

void md_initView(int w, int h)
{
    view_w = w;
    view_h = h;
    int top = 0, rows = LCD_HEIGHT;
#ifdef HAVE_ONSCREEN_PAD
    rows = cgl_touch_rows(&top);
#endif
    unsigned int sx = (LCD_WIDTH << 16) / w;
    unsigned int sy = (rows << 16) / h;
    view_scale = sx < sy ? sx : sy;
    view_pw = (w * view_scale) >> 16;
    view_ph = (h * view_scale) >> 16;
    view_ox = (LCD_WIDTH - view_pw) / 2;
    view_oy = top + (rows - view_ph) / 2;
    view_fscale = MIN(view_scale, 1u << 16);
    view_fw = MIN(view_pw, w);
    view_fh = MIN(view_ph, h);
    for (int x = 0, px = 0; x < view_fw; x++)
        for (int px1 = shown_end(x); px < px1; px++)
            view_column[px] = x;
}

void md_drawRect(float x, float y, float w, float h, unsigned char r,
                 unsigned char g, unsigned char b)
{
    fill((int)x, (int)y, (int)w, (int)h, color_index(r, g, b));
}

void md_drawCharacter(unsigned char grid[CHARACTER_HEIGHT][CHARACTER_WIDTH][3],
                      float x, float y, int hash)
{
    (void)hash;
    int ix = (int)floorf(x), iy = (int)floorf(y);
    for (int cy = 0; cy < CHARACTER_HEIGHT; cy++) {
        for (int cx = 0; cx < CHARACTER_WIDTH; cx++) {
            unsigned char *p = grid[cy][cx];
            if (p[0] | p[1] | p[2])
                fill(ix + cx, iy + cy, 1, 1,
                     color_index(p[0], p[1], p[2]));
        }
    }
}

void md_clearView(unsigned char r, unsigned char g, unsigned char b)
{
    rb->memset(view_fb, color_index(r, g, b), view_fw * view_fh);
}

/* The area around the view stays black, as in the other ported games. */
void md_clearScreen(unsigned char r, unsigned char g, unsigned char b)
{
    (void)r; (void)g; (void)b;
}

void md_consoleLog(char *msg)
{
    (void)msg;
}

unsigned int md_getSeed(void)
{
    return (unsigned int)*rb->current_tick * 2654435761u;
}

static uint32_t line_sum(const unsigned char *line)
{
    uint32_t sum = 0;
    for (int x = 0; x < view_fw; x++)
        sum = sum * 16777619u + line[x];
    return sum;
}

/* Only the lines that changed are enlarged, and the LCD gets the rows from
 * the first of them to the last: a panel can take longer than a frame of the
 * game for all. */
static void present(void)
{
    static fb_data row[LCD_WIDTH];
    fb_data colors[COLOR_COUNT];
    const unsigned char *line = view_fb;
    int first = view_ph, last = 0;
    for (int i = 0; i < COLOR_COUNT; i++)
        colors[i] = LCD_RGBPACK(colorRgbs[i].r, colorRgbs[i].g,
                                colorRgbs[i].b);
    for (int y = 0, top = 0; y < view_fh; y++, line += view_fw) {
        int bottom = shown_end(y);
        uint32_t sum = line_sum(line);
        if (view_stale || sum != view_sums[y]) {
            view_sums[y] = sum;
            first = MIN(first, top);
            last = bottom;
            for (int px = 0; px < view_pw; px++)
                row[px] = colors[line[view_column[px]]];
            for (int py = top; py < bottom; py++)
                rb->lcd_bitmap_part(row, 0, 0, LCD_WIDTH, view_ox,
                                    view_oy + py, view_pw, 1);
        }
        top = bottom;
    }
    view_stale = false;
    if (first < last)
        rb->lcd_update_rect(view_ox, view_oy + first, view_pw, last - first);
}

/* --------------------------------------------------------------- sound */

/* The synth runs in the mixer callback and lives in cgl_audio.c, which is
 * built without the FPU; this side converts the library's float times. */
float md_getAudioTime(void)
{
    return (float)cgl_audio_clock() / (float)cgl_audio_rate();
}

void md_playTone(float freq, float duration, float when)
{
    uint32_t rate = cgl_audio_rate();
    if (!rate || freq < 20.0f || freq > 8000.0f)
        return;
    uint32_t start = (uint32_t)(when * rate);
    /* phase wraps at 2^32 once per cycle */
    cgl_audio_tone(start, start + (uint32_t)(duration * rate) + 1,
                   (uint32_t)(freq * (4294967296.0f / (float)rate)));
}

void md_stopTone(void)
{
    cgl_audio_stop_tones();
}

/* ---------------------------------------------------------------- loop */

enum run_result { RUN_PAUSE, RUN_QUIT_GAME, RUN_USB, RUN_LEAVE };

/* Frames are paced at 60 fps from the 100 Hz tick. */
static enum run_result run_game_loop(void);

static enum run_result run_game(void)
{
    unsigned saved_bg = rb->lcd_get_background();
#ifdef HAVE_ONSCREEN_PAD
    cgl_touch_play_begin();
    enum run_result res = run_game_loop();
    cgl_touch_play_end();
#else
    enum run_result res = run_game_loop();
#endif
    rb->lcd_set_background(saved_bg);
    rb->lcd_setfont(FONT_UI);
    return res;
}

static enum run_result run_game_loop(void)
{
    long start = *rb->current_tick;
    long frame = 0;
    view_stale = true;
#ifndef HAVE_ONSCREEN_PAD
    long chord_since = -1;
#ifdef TS17_LARK
    hint_strip_draw("On/off=menu", view_oy + view_ph);
#else
    hint_strip_draw("Hold Sel+Up=menu", view_oy + view_ph);
#endif
    rb->lcd_update();
#endif
    for (;;) {
        long due = start + frame * HZ / 60;
        long now = *rb->current_tick;
        if (now < due) {
            rb->sleep(1);
            continue;
        }
        if (now - due > HZ / 4) { /* fell behind: resync instead of racing */
            start = now;
            frame = 0;
        }
        frame++;

#ifdef HAVE_ONSCREEN_PAD
        switch (cgl_touch_read()) {
        case CGL_TOUCH_MENU:
            return RUN_PAUSE;
        case CGL_TOUCH_LEAVE:
            return RUN_LEAVE;
        case CGL_TOUCH_USB:
            return RUN_USB;
        default:
            break;
        }
#else
        /* SELECT is also the power key: holding it as a game button raises
         * SYS_POWEROFF, which must not shut the player down mid-game. */
        int ev = rb->button_get(false);
        if (ev != SYS_POWEROFF &&
            rb->default_event_handler(ev) == SYS_USB_CONNECTED)
            return RUN_USB;
        int b = rb->button_status();
        bool menu = PAUSE_HELD(b);
        if (!menu)
            chord_since = -1;
        else if (chord_since < 0)
            chord_since = now;
        else if (now - chord_since >= PAUSE_TICKS)
            return RUN_PAUSE;
        /* the menu chord is not passed to the game */
#ifdef HAVE_PAD_BUTTONS
        /* Options / PS open the pause menu; A is the game button, B the
         * game's second (virtual B) button */
        if (b & (BUTTON_PAD_MENU | BUTTON_PAD_HOME))
            return RUN_PAUSE;
        setButtonState(b & BTN_LEFT, b & BTN_RIGHT, !menu && (b & BTN_UP),
                       b & BTN_DOWN, b & BUTTON_PAD_B,
                       !menu && (b & (BTN_ACTION | BUTTON_PAD_A)));
#else
        setButtonState(b & BTN_LEFT, b & BTN_RIGHT, !menu && (b & BTN_UP),
                       b & BTN_DOWN, false, !menu && (b & BTN_ACTION));
#endif
#endif /* HAVE_ONSCREEN_PAD */

        updateFrame();
        present();
        if (isQuitToMenuRequested)
            return RUN_QUIT_GAME;
        /* a game slower than 60 fps is always due and never sleeps above:
         * let the other threads (codec, heartbeat) run once a frame */
        rb->yield();
    }
}

/* --------------------------------------------------------------- menus */

#define MAX_HELP_LINES 16
static char help_text[400];
static const char *help_lines[MAX_HELP_LINES];
static int help_count;

static const char *help_get_name(int item, void *data, char *buf, size_t len)
{
    (void)data; (void)buf; (void)len;
    return help_lines[item];
}

static void show_lines(const char *title)
{
    struct simplelist_info info;
    rb->simplelist_info_init(&info, (char *)title, help_count, NULL);
    info.get_name = help_get_name;
    rb->simplelist_show_list(&info);
}

static void add_line(const char *s)
{
    if (help_count < MAX_HELP_LINES)
        help_lines[help_count++] = s;
}

static void show_help(int game)
{
    const char *d = getGame(game).description;
    help_count = 0;
    rb->strlcpy(help_text, d, sizeof(help_text));
    char *p = help_text;
    while (*p && help_count < MAX_HELP_LINES - 8) {
        help_lines[help_count++] = p;
        char *nl = rb->strchr(p, '\n');
        if (!nl)
            break;
        *nl = '\0';
        p = nl + 1;
    }
    add_line("");
#ifdef HAVE_ONSCREEN_PAD
    if (getGame(game).options.usesDirections) {
        add_line("A: the game button");
        add_line("The cross: directions");
        add_line("Start or Power held: menu");
        add_line("Power sign on the pad: leave");
    } else {
        add_line("The whole screen is the");
        add_line("game button: touch it");
        add_line("anywhere, or hold");
        add_line("Top right corner, a");
        add_line("swipe up from the");
        add_line("bottom or Power");
        add_line("held: menu");
    }
#else
#ifdef HAVE_GAME_KEYS
    add_line("Menu: the game button");
#else
    add_line("SELECT: the game button");
#endif
    add_line("Arrows: directions");
#ifdef TS17_LARK
    add_line("On/off (tap): menu");
#else
    static char keys[32];
    add_line(menu_key_words("SELECT+UP (hold): menu", keys, sizeof(keys)));
#endif
#ifdef HAVE_PAD_BUTTONS
    add_line("Pad: A/B, Options=menu");
#endif
#endif /* HAVE_ONSCREEN_PAD */
    show_lines("Help");
}

static void show_about(void)
{
    help_count = 0;
    add_line("Crisp Game Lib");
    add_line("Portable, games by");
    add_line("ABA Games (Kenta Cho)");
    add_line("github.com/abagames/");
    add_line("crisp-game-lib-portable");
    add_line("License: MIT");
    add_line("(c) 2022 ABA Games");
    add_line("Rockbox port: YP3");
    add_line("Full text: LICENSE.txt");
    add_line("in " LICENSES_DIR);
    add_line("games/cgl/");
    show_lines("About");
}

static unsigned char menu_title[28];

/* The ways out come before what a touch player's screen may have to scroll to */
enum { M_START, M_HELP, M_SOUND, M_BACK, M_QUIT, M_PLAYBACK, M_ABOUT };

#ifdef HAVE_ONSCREEN_PAD
static bool goes_home;      /* Home left the opening menu */
#endif

/* Returns true to quit the plugin, false to go back to the launcher. */
static bool game_menu(int game)
{
    int sel = 0;
    static bool started;
    MENUITEM_STRINGLIST(new_menu, menu_title, NULL,
                        "Start", "Help", "Toggle Sound", "Back to Game List",
                        "Quit", "Playback Control", "About");
    MENUITEM_STRINGLIST(running_menu, menu_title, NULL,
                        "Resume", "Help", "Toggle Sound", "Back to Game List",
                        "Quit", "Playback Control", "About");
    rb->strlcpy((char *)menu_title, getGame(game).title, sizeof(menu_title));
    if (!menu_title[0])
        rb->strlcpy((char *)menu_title, "Crisp Game", sizeof(menu_title));
    playback_control_init(NULL);
    rb->button_clear_queue();
    started = false;
#ifdef HAVE_ONSCREEN_PAD
    /* Home comes as itself on the pad too, and not as Back to the list */
    static const bool knows_home = true;
    pad_game_home_waits_for(&knows_home);
#endif

    for (;;) {
        int r = plugin_do_menu_home(started ? &running_menu : &new_menu, &sel, NULL,
                            false);
        if (r == GO_TO_PREVIOUS)    /* Back: to the game, or the list */
            r = started ? M_START : M_BACK;
#ifdef HAVE_ONSCREEN_PAD
        if (r == GO_TO_ROOT && started)     /* Home never ends a game */
            r = M_START;
#endif
        switch (r) {
        case M_START: {
            if (!started)
                restartGame(game);
            started = true;
            enum run_result res = run_game();
            md_stopTone();
            if (res == RUN_USB || res == RUN_LEAVE)
                return true;
            if (res == RUN_QUIT_GAME)
                started = false;
            rb->button_clear_queue();
            break;
        }
        case M_HELP:
            show_help(game);
            break;
        case M_SOUND:
            toggleSound();
            rb->splash(HZ, isSoundEnabled ? "Sound on" : "Sound off");
            break;
        case M_PLAYBACK:
            if (playback_control(NULL))
                return true;
            break;
        case M_ABOUT:
            show_about();
            break;
#ifdef HAVE_ONSCREEN_PAD
        case GO_TO_ROOT:
            goes_home = true;
            return true;
#endif
        case M_BACK:
            return false;
        case M_QUIT:
        case MENU_ATTACHED_USB:
            return true;
        default:
            break;
        }
    }
}

/* Everything with FP code runs in here: plugin_start must have none, or
 * its prologue saves FP registers before access is on (fpucheck.py). */
static enum plugin_status __attribute__((noinline)) cgl_main(void)
{
    size_t size;
    initGame();
    Options view = getGame(1).options;
    view_fb = rb->plugin_get_buffer(&size);
    if (size < (size_t)view.viewSizeX * view.viewSizeY) {
        rb->splash(HZ * 2, "Not enough memory");
        return PLUGIN_ERROR;
    }

    rb->lcd_set_backdrop(NULL);
    backlight_ignore_timeout();
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(true);
#endif
    cgl_audio_open();
    if (rb->audio_status()) /* leave music alone unless asked */
        disableSound();

#ifdef HAVE_ONSCREEN_PAD
    bool quit = !cgl_touch_begin(getGame(1).options.usesDirections) ||
                game_menu(1);
    cgl_touch_end();
    enum plugin_status status = goes_home ? PLUGIN_GOTO_ROOT : PLUGIN_OK;
#else
    enum plugin_status status = PLUGIN_OK;
    bool quit = game_menu(1);
#endif

    cgl_audio_close();
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(false);
#endif
    backlight_use_settings();
    if (!quit)
        return rb->plugin_open(CGL_LAUNCHER, NULL);
    return status;
}

enum plugin_status plugin_start(const void *param)
{
    (void)param;
    plugin_fpu_enable(true);
    enum plugin_status ret = cgl_main();
    plugin_fpu_enable(false);
    return ret;
}
