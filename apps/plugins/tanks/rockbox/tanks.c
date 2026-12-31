/* Tanks! CE for Rockbox: menus, input and the frame loop.
 * Tanks! CE by commandblockguy (https://github.com/commandblockguy/tanks-ce),
 * MIT, see ../LICENSE. The physics, shell and mine code and the AI in
 * ../engine are the original's; this file, the renderer and the missions
 * are new for this port.
 *
 * Keys: the D-pad drives the tank. SELECT is the aim modifier: SELECT alone
 * (tap) fires, while it is held LEFT/RIGHT turn the barrel, UP aims at the
 * nearest enemy and DOWN lays a mine. Holding SELECT+UP (the aim chord) for
 * a second opens the pause menu. SELECT is also the power key, so
 * SYS_POWEROFF is dropped while playing.
 *
 * On-screen pad: A fires, Select aims at the nearest enemy. B tapped lays a
 * mine; while it is held LEFT/RIGHT turn the barrel instead of driving. */
#include "plugin.h"
#include "lib/licenses.h"
#include "lib/helper.h"
#include "lib/display_text.h"
#include "lib/playback_control.h"
#include "../engine/tanks_core.h"
#if CONFIG_KEYPAD == YP3_PAD
#include "lib/text_screen.h"
#endif
#ifdef HAVE_ONSCREEN_PAD
#include "lib/pad_game.h"
#include "lib/pad_keys.h"
#endif

#define FRAME_TICKS 3
#define PAUSE_TICKS HZ /* SELECT+UP is the aim chord: hold 1000 ms */
#define MOVE_UP 1
#define MOVE_DOWN 2
#define MOVE_LEFT 4
#define MOVE_RIGHT 8

#if LCD_WIDTH < 128 || LCD_HEIGHT < 160 || !defined(HAVE_LCD_COLOR)
#error "Tanks needs a colour LCD of at least 128x160"
#endif

static int start_level;     /* menu setting */
static bool playing;        /* a game is in progress (Resume) */
static int tick;

static unsigned last_rgb = 0xffffffffu;

static void pen_color(unsigned rgb)
{
    if (rgb != last_rgb) {
        rb->lcd_set_foreground(LCD_RGBPACK(rgb >> 16, (rgb >> 8) & 0xff, rgb & 0xff));
        last_rgb = rgb;
    }
}

void tv_fill(int x, int y, int w, int h, unsigned rgb)
{
    pen_color(rgb);
    rb->lcd_fillrect(x, y, w, h);
}

void tv_line(int x1, int y1, int x2, int y2, unsigned rgb)
{
    pen_color(rgb);
    rb->lcd_drawline(x1, y1, x2, y2);
}

static void show_text(const char *text)
{
    static char buf[560];
    static char *words[110];
    int n = 0;
    char *p;
    rb->strlcpy(buf, text, sizeof(buf));
    for (p = buf; *p && n < (int)ARRAYLEN(words) - 1;) {
        words[n++] = p;
        while (*p && *p != ' ' && *p != '\n')
            p++;
        if (*p == '\n') {
            *p++ = '\0';
            words[n++] = (char *)"";
        } else if (*p) {
            *p++ = '\0';
        }
    }
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_clear_display();
    rb->lcd_setfont(FONT_UI);
    display_text(n, words, NULL, NULL, true);
    rb->lcd_setfont(FONT_SYSFIXED);
}

#ifdef HAVE_ONSCREEN_PAD
static void hud_number(int line, const char *name, int number)
{
    int y = 6 + line * 40;

    rb->lcd_set_foreground(LCD_RGBPACK(150, 150, 150));
    rb->lcd_putsxy(PLAY_W + 4, y, name);
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_setfont(FONT_UI);
    rb->lcd_putsxyf(PLAY_W + 4, y + 10, "%d", number);
    rb->lcd_setfont(FONT_SYSFIXED);
}

/* beside the playfield */
static void hud(void)
{
    rb->lcd_set_foreground(LCD_BLACK);
    rb->lcd_fillrect(PLAY_W, 0, LCD_WIDTH - PLAY_W, PLAY_H);
    hud_number(0, "Mission", tanks_level() + 1);
    hud_number(1, "Foes", tanks_enemies());
    hud_number(2, "Lives", tanks_lives());
    hud_number(3, "Kills", tanks_kills());
}
#else
static void hud(void)
{
    char buf[32];
    rb->lcd_set_foreground(LCD_BLACK);
    rb->lcd_fillrect(0, PLAY_H, LCD_WIDTH, LCD_HEIGHT - PLAY_H);
    rb->lcd_set_foreground(LCD_RGBPACK(220, 220, 220));
    rb->snprintf(buf, sizeof(buf), "Mission %d  Foes %d", tanks_level() + 1, tanks_enemies());
    rb->lcd_putsxy(2, PLAY_H + 2, buf);
    rb->snprintf(buf, sizeof(buf), "Lives %d  Kills %d", tanks_lives(), tanks_kills());
    rb->lcd_putsxy(2, PLAY_H + 12, buf);
}
#endif

static void present(void)
{
    last_rgb = 0xffffffffu;
    tanks_draw(tick);
    hud();
    rb->lcd_update();
}

#ifdef HAVE_ONSCREEN_PAD
static void banner_line(const char *text, int y)
{
    int w;

    rb->lcd_getstringsize(text, &w, NULL);
    rb->lcd_putsxy((PLAY_W - w) / 2, y, text);
}

static void banner(const char *a, const char *b)
{
    int line = rb->font_get(FONT_UI)->height, h = (b ? 2 : 1) * line + 16;
    int y = (PLAY_H - h) / 2;

    present();
    rb->lcd_set_foreground(LCD_BLACK);
    rb->lcd_fillrect(8, y, PLAY_W - 16, h);
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_setfont(FONT_UI);
    banner_line(a, y + 8);
    if (b)
        banner_line(b, y + 8 + line);
    rb->lcd_setfont(FONT_SYSFIXED);
    rb->lcd_update();
}
#else
static void banner(const char *a, const char *b)
{
    present();
    rb->lcd_set_foreground(LCD_BLACK);
    rb->lcd_fillrect(8, 50, 112, 34);
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_putsxy(14, 56, a);
    if (b)
        rb->lcd_putsxy(14, 68, b);
    rb->lcd_update();
}
#endif

enum play_result { PLAY_GOES_ON, PLAY_MENU, PLAY_LOST_LIFE, PLAY_CLEARED,
                   PLAY_OVER, PLAY_LEAVE, PLAY_USB };

/* what the player does in one step (tanks_step()) */
struct controls {
    int move, turn, fire, mine, aim;
};

#ifdef HAVE_ONSCREEN_PAD
#define MINE_TAP (HZ * 3 / 10)  /* B let go within this lays a mine */

static struct {
    unsigned previous;  /* the buttons of the last step */
    long b_since;
    bool turned;        /* B has turned the barrel */
} input;

static void input_reset(void)
{
    rb->memset(&input, 0, sizeof(input));
    input.previous = rb->button_status();
    input.turned = true;
}

static enum play_result read_controls(struct controls *c)
{
    unsigned status = 0, pressed, released;
    long ev;

    /* the queue too: a tap may be over by now */
    while ((ev = rb->button_get(false)) != BUTTON_NONE) {
        if (rb->default_event_handler(ev) == SYS_USB_CONNECTED)
            return PLAY_USB;
        if (!IS_SYSEVENT(ev) && !(ev & (BUTTON_REL | BUTTON_REPEAT)))
            status |= ev;
    }
    status |= rb->button_status();
    pressed = status & ~input.previous;
    released = input.previous & ~status;
    input.previous = status;

    if (pressed & BUTTON_PAD_HOME)
        return PLAY_LEAVE;
    if (pressed & BUTTON_PAD_MENU)
        return PLAY_MENU;

    c->fire = !!(pressed & BUTTON_PAD_A);
    c->aim = !!(status & BUTTON_PAD_Y);
    if (pressed & BUTTON_PAD_B) {
        input.b_since = *rb->current_tick;
        input.turned = false;
    }
    if (status & BUTTON_PAD_B) {
        c->turn = pad_directions(status, 0, 0, 0, 1) -
                  (int)pad_directions(status, 0, 0, 1, 0);
        if (c->turn)
            input.turned = true;
    } else {
        c->move = pad_directions(status, MOVE_UP, MOVE_DOWN,
                                 MOVE_LEFT, MOVE_RIGHT);
    }
    if ((released & BUTTON_PAD_B) && !input.turned &&
        !TIME_AFTER(*rb->current_tick, input.b_since + MINE_TAP))
        c->mine = 1;
    /* a game controller's shoulder buttons */
    if (status & BUTTON_PAD_L1)
        c->turn = -1;
    if (status & BUTTON_PAD_R1)
        c->turn = 1;
    return PLAY_GOES_ON;
}
#else
static struct {
    bool sel_down, chord;
    long hold_start;
#ifdef HAVE_PAD_BUTTONS
    long pad_held;
#endif
} input;

static void input_reset(void)
{
    rb->memset(&input, 0, sizeof(input));
}

static enum play_result read_controls(struct controls *c)
{
    long ev;

    while ((ev = rb->button_get(false)) != BUTTON_NONE) {
        if (ev == SYS_POWEROFF)
            continue; /* SELECT is the fire/aim key */
#ifdef TS17_LARK
        /* SELECT+UP can't be pressed on the TS17: a tap of on/off */
        if (ev == (BUTTON_POWER | BUTTON_REL))
            return PLAY_MENU;
#endif
#ifdef HAVE_GAME_KEYS   /* the centre aims, below */
        if (ev & BUTTON_SELECT)
            continue;
#endif
        if (ev == BUTTON_SELECT) {
            input.sel_down = true;
            input.chord = false;
        } else if (ev == (BUTTON_SELECT | BUTTON_REL)) {
            if (input.sel_down && !input.chord)
                c->fire = 1;
            input.sel_down = false;
        } else if (ev == (BUTTON_SELECT | BUTTON_REPEAT)) {
            /* long SELECT alone: nothing */
        } else if (input.sel_down && ev == BUTTON_DOWN) {
            c->mine = 1;
            input.chord = true;
#ifdef HAVE_PAD_BUTTONS
        } else if (ev & BUTTON_PAD_ALL) {
            /* a press carries every held button: act on new ones */
            long pad = ev & BUTTON_PAD_ALL, pressed = 0;
            if (ev & BUTTON_REL) {
                input.pad_held &= ~pad;
            } else if (!(ev & BUTTON_REPEAT)) {
                pressed = pad & ~input.pad_held;
                input.pad_held = pad;
            }
            if (pressed & BUTTON_PAD_A)
                c->fire = 1;
            if (pressed & BUTTON_PAD_B)
                c->mine = 1;
            if (pressed & (BUTTON_PAD_MENU | BUTTON_PAD_HOME))
                return PLAY_MENU;
#endif
        } else if (rb->default_event_handler(ev) == SYS_USB_CONNECTED) {
            return PLAY_USB;
        }
    }

    int st = rb->button_status();
    /* From the live state: SELECT and UP pressed in the same tick
     * arrive as one event, so sel_down alone would miss the chord. */
    if ((st & (BUTTON_SELECT | BUTTON_UP)) == (BUTTON_SELECT | BUTTON_UP)) {
        input.sel_down = true;
        input.chord = true;
        if (!input.hold_start)
            input.hold_start = *rb->current_tick;
        else if (TIME_AFTER(*rb->current_tick, input.hold_start + PAUSE_TICKS))
            return PLAY_MENU;
    } else {
        input.hold_start = 0;
    }
    if (input.sel_down) {
        if (st & BUTTON_LEFT) { c->turn = -1; input.chord = true; }
        if (st & BUTTON_RIGHT) { c->turn = 1; input.chord = true; }
        if (st & BUTTON_UP) { c->aim = 1; input.chord = true; }
    } else {
        if (st & BUTTON_UP) c->move |= MOVE_UP;
        if (st & BUTTON_DOWN) c->move |= MOVE_DOWN;
        if (st & BUTTON_LEFT) c->move |= MOVE_LEFT;
        if (st & BUTTON_RIGHT) c->move |= MOVE_RIGHT;
        if ((c->move & (MOVE_UP | MOVE_DOWN)) == (MOVE_UP | MOVE_DOWN))
            c->move &= ~(MOVE_UP | MOVE_DOWN);
        if ((c->move & (MOVE_LEFT | MOVE_RIGHT)) == (MOVE_LEFT | MOVE_RIGHT))
            c->move &= ~(MOVE_LEFT | MOVE_RIGHT);
    }

#ifdef HAVE_PAD_BUTTONS
    if (st & BUTTON_PAD_L1) c->turn = -1;
    if (st & BUTTON_PAD_R1) c->turn = 1;
    if (st & BUTTON_PAD_Y) c->aim = 1;
#endif
#ifdef HAVE_GAME_KEYS
    if (st & BUTTON_SELECT) c->aim = 1;
#endif
    return PLAY_GOES_ON;
}
#endif

static enum play_result play(void)
{
    long next = *rb->current_tick;

    rb->lcd_clear_display();
    input_reset();
    for (;;) {
        struct controls c = { 0 };
        enum play_result result = read_controls(&c);

        if (result != PLAY_GOES_ON)
            return result;
        switch (tanks_step(c.move, c.turn, c.fire, c.mine, c.aim)) {
        case TS_NEXT_LEVEL: return PLAY_CLEARED;
        case TS_LOST_LIFE: return PLAY_LOST_LIFE;
        case TS_GAME_OVER: return PLAY_OVER;
        default: break;
        }
        tick++;
        present();

        next += FRAME_TICKS;
        long now = *rb->current_tick;
        if (next > now)
            rb->sleep(next - now);
        else
            next = now;
    }
}

/* One game. PLAY_MENU: to the menu; PLAY_LEAVE, PLAY_USB: out of the plugin */
static enum play_result game_loop(bool resume)
{
    char buf[32];

    if (!resume) {
        tanks_new_game();
        tanks_begin_level(start_level);
        playing = true;
        rb->snprintf(buf, sizeof(buf), "Mission %d", start_level + 1);
        banner(buf, tanks_level_name(start_level));
        rb->sleep(HZ * 3 / 2);
    }
    for (;;) {
        enum play_result result = play();

        switch (result) {
        default:
            return result;
        case PLAY_LOST_LIFE:
            rb->snprintf(buf, sizeof(buf), "%d lives left", tanks_lives());
            banner("Tank destroyed", buf);
            rb->sleep(HZ * 3 / 2);
            tanks_retry_level();
            break;
        case PLAY_CLEARED: {
            int next = tanks_level() + 1;
            banner("Mission cleared!", NULL);
            rb->sleep(HZ * 3 / 2);
            if (next >= tanks_level_count()) {
                banner("All missions", "cleared!");
                rb->sleep(HZ * 2);
                playing = false;
                return PLAY_MENU;
            }
            tanks_begin_level(next);
            rb->snprintf(buf, sizeof(buf), "Mission %d", next + 1);
            banner(buf, tanks_level_name(next));
            rb->sleep(HZ * 3 / 2);
            break;
        }
        case PLAY_OVER:
            rb->snprintf(buf, sizeof(buf), "%d kills", tanks_kills());
            banner("Game over", buf);
            rb->sleep(HZ * 2);
            playing = false;
            return PLAY_MENU;
        }
        rb->button_clear_queue();
    }
}

static enum play_result run_game(bool resume)
{
#ifdef HAVE_ONSCREEN_PAD
    /* the menus have the whole panel (plugin_start()) */
    pad_full_ui_end();
    enum play_result result = game_loop(resume);
    pad_full_ui_begin();
    return result;
#else
    return game_loop(resume);
#endif
}

static void help(void)
{
    show_text("Destroy every enemy tank to clear a mission. Shells bounce "
              "off walls; yellow tanks lay mines and mines blow up "
              "destructible blocks.\n"
#ifdef HAVE_ONSCREEN_PAD
              "D-pad: drive.\nA: fire.\n"
              "Select: aim at the nearest enemy.\n"
              "B held: left and right turn the barrel, for shots off a wall.\n"
              "B tapped: lay a mine.\n" PAD_HELP_MENU "\n"
              PAD_HELP_LEAVE);
#elif defined(HAVE_GAME_KEYS)
              "Arrows: drive.\nMenu: fire.\n"
              "Center: aim at the nearest enemy.\n"
              "Back: lay a mine.\nHold Center: pause menu.");
#else
              "D-pad: drive.\nSELECT tap: fire.\n"
              "Hold SELECT and press: LEFT/RIGHT turn the barrel, UP aim at "
              "the nearest enemy, DOWN lay a mine.\n"
              "Hold SELECT+UP for a second (1000 ms; it is also the aim chord): pause menu.");
#endif
}

static void about(void)
{
    show_text("Tanks! CE\nby commandblockguy\n"
              "github.com/commandblockguy/tanks-ce\n"
              "License: MIT (full text: LICENSE.txt in " LICENSES_DIR " games/tanks/). "
              "Based on Tanks! from Wii Play, not affiliated. The missions "
              "and graphics of this version are new.\n"
              "Rockbox port for the YP3 player.");
}

static void settings(void)
{
    static const struct opt_items names[10] = {
        { "1", -1 }, { "2", -1 }, { "3", -1 }, { "4", -1 }, { "5", -1 },
        { "6", -1 }, { "7", -1 }, { "8", -1 }, { "9", -1 }, { "10", -1 } };
    rb->set_option("Start mission", &start_level, RB_INT, names,
                   tanks_level_count() < 10 ? tanks_level_count() : 10, NULL);
}

enum { M_START, M_NEW, M_SETTINGS, M_HELP, M_ABOUT, M_PLAYBACK, M_QUIT };

enum plugin_status plugin_start(const void *parameter)
{
#if CONFIG_KEYPAD == YP3_PAD
    if (exit_hint(EXIT_HINT_UP_CENTER))
        return PLUGIN_USB_CONNECTED;
#endif
    MENUITEM_STRINGLIST(m, "Tanks!", NULL, "Start / Resume", "New Game",
                        "Settings", "Help", "About", "Playback Control", "Quit");
    int sel = 0;
    enum play_result result = PLAY_MENU;
    (void)parameter;

#ifdef HAVE_ONSCREEN_PAD
    if (!pad_game_begin(ONSCREEN_PAD_CANVAS_H))
        return PLUGIN_ERROR;
    pad_game_home_waits_for(&playing);
    pad_full_ui_begin();
#endif
    rb->lcd_set_viewport(NULL);
    rb->lcd_set_backdrop(NULL);
    rb->lcd_set_background(LCD_BLACK); /* text on the black HUD and banners */
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_setfont(FONT_SYSFIXED);
    backlight_ignore_timeout();
    tanks_seed((unsigned)*rb->current_tick * 2654435761u);

    for (;;) {
        int r = plugin_do_menu(&m, &sel, NULL, false);
        if (r == GO_TO_PREVIOUS)    /* Back: to the game, or out if none runs */
            r = playing ? M_START : M_QUIT;
        switch (r) {
        case M_START:
            result = run_game(playing);
            break;
        case M_NEW:
            result = run_game(false);
            break;
        case M_SETTINGS: settings(); break;
        case M_HELP: help(); break;
        case M_ABOUT: about(); break;
        case M_PLAYBACK:
            if (playback_control(NULL))
                result = PLAY_USB;
            break;
        case MENU_ATTACHED_USB:
            result = PLAY_USB;
            break;
        case M_QUIT:
            goto done;
        }
        if (result != PLAY_MENU)
            break;
        rb->button_clear_queue();
    }
done:
    backlight_use_settings();
#ifdef HAVE_ONSCREEN_PAD
    pad_game_end();
#endif
    return result == PLAY_USB ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
}
