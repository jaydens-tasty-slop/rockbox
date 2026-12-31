/* RUMBLO for Rockbox: menus, input and the frame loop.
 * RUMBLO by Techcrafter (https://github.com/Techcrafter/RUMBLO), LGPL-3.0,
 * see ../LICENSE. game.c/view.c/assets.c are derived from its source and art.
 *
 * Keys: LEFT/RIGHT move, UP jump, DOWN shield, SELECT attack (hold to
 * repeat). Hold SELECT+UP for a second for the pause menu (the combo is
 * a plausible fighting move, so it is 1000 ms rather than 500). SELECT is also
 * the power key, so SYS_POWEROFF is dropped while fighting.
 * The on-screen pad: LEFT/RIGHT, UP or B jump, DOWN shield, A attack, Start
 * for the pause menu. */
#include "plugin.h"
#include "lib/licenses.h"
#include "lib/helper.h"
#include "lib/display_text.h"
#include "lib/playback_control.h"
#include "lib/hint_strip.h"
#include "game.h"
#include "view.h"
#include "assets.h"
#ifdef HAVE_ONSCREEN_PAD
#include "lib/pad_game.h"
#include "lib/pad_keys.h"
#endif

#define ARENA_X 0
#ifdef HAVE_ONSCREEN_PAD
#define ARENA_Y 0
#define SCREEN_H ONSCREEN_PAD_CANVAS_H
#else
#define ARENA_Y 8
#define SCREEN_H LCD_HEIGHT
#endif
#define FRAME_TICKS (HZ / 20)
#define PAUSE_TICKS HZ     /* Select+Up held 1 s, however slow the frames */

#if LCD_WIDTH < 128 || LCD_HEIGHT < 128 || !defined(HAVE_LCD_COLOR)
#error "RUMBLO needs a colour LCD of at least 128x128"
#endif

struct settings {
    int map;        /* 0, 1, 2 = random */
    int character;  /* 0, 1 */
    int opponent;   /* 0, 1 */
    int difficulty; /* 0..2, 3 = random */
};
static struct settings cfg = { 0, 0, 1, 1 };

static const struct opt_items map_names[] = {
    { "Sky Arena", -1 }, { "Lava Pillars", -1 }, { "Random", -1 } };
static const struct opt_items char_names[] = {
    { "Blue Fighter", -1 }, { "Orange Fighter", -1 } };
static const struct opt_items diff_names[] = {
    { "Easy", -1 }, { "Normal", -1 }, { "Hard", -1 }, { "Random", -1 } };

static struct game game;
static bool fighting; /* a fight is in progress (Resume) */

static pixel_t pack(int r, int g, int b)
{
    return LCD_RGBPACK(r, g, b);
}

static void show_text(const char *text)
{
    static char buf[480];
    static char *words[96];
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
    rb->lcd_set_background(LCD_BLACK);
    rb->lcd_clear_display();
    rb->lcd_setfont(FONT_UI);
    display_text(n, words, NULL, NULL, true);
    rb->lcd_setfont(FONT_SYSFIXED);
}

static void draw_arena(int screen, bool fighters)
{
    static pixel_t band[VIEW_W * BAND_H];
    for (int y = 0; y < VIEW_H; y += BAND_H) {
        view_screen(band, y, screen);
        if (fighters)
            view_fighters(band, y, &game);
        rb->lcd_bitmap((const fb_data *)band, ARENA_X, ARENA_Y + y, VIEW_W, BAND_H);
    }
}

static void update_screen(void)
{
#ifdef HAVE_ONSCREEN_PAD
    rb->lcd_update_rect(0, 0, LCD_WIDTH, SCREEN_H);
#else
    rb->lcd_update();
#endif
}

static void hearts(int x, int y, int n, unsigned color)
{
    rb->lcd_set_foreground(color);
    for (int i = 0; i < START_LIVES; i++) {
        if (i < n)
            rb->lcd_fillrect(x + i * 10, y, 8, 8);
        else
            rb->lcd_drawrect(x + i * 10, y, 8, 8);
    }
}

#ifdef HAVE_ONSCREEN_PAD
static void hud_lives(int x, const char *who, int lives, unsigned color)
{
    int w, h, middle = (ARENA_Y + VIEW_H + SCREEN_H) / 2;
    rb->lcd_getstringsize(who, &w, &h);
    rb->lcd_set_foreground(LCD_RGBPACK(230, 230, 230));
    rb->lcd_putsxy(x, middle - h / 2, who);
    hearts(x + w + 8, middle - 4, lives, color);
}

static void hud(void)
{
    hud_lives(8, "YOU", game.f[0].lives, LCD_RGBPACK(60, 140, 255));
    hud_lives(LCD_WIDTH / 2 + 24, "CPU", game.f[1].lives, LCD_RGBPACK(255, 110, 50));
}
#else
static void hud(void)
{
    rb->lcd_set_foreground(LCD_RGBPACK(230, 230, 230));
    rb->lcd_putsxy(4, ARENA_Y + VIEW_H + 2, "YOU");
    hearts(40, ARENA_Y + VIEW_H + 4, game.f[0].lives, LCD_RGBPACK(60, 140, 255));
    rb->lcd_set_foreground(LCD_RGBPACK(230, 230, 230));
    rb->lcd_putsxy(4, ARENA_Y + VIEW_H + 15, "CPU");
    hearts(40, ARENA_Y + VIEW_H + 17, game.f[1].lives, LCD_RGBPACK(255, 110, 50));
    rb->lcd_setfont(FONT_SYSFIXED);
    rb->lcd_set_foreground(HINT_STRIP_FG);
    rb->lcd_putsxy(2, LCD_HEIGHT - 3 * HINT_STRIP_LINE, "L/R=move  Up=jump");
    #ifdef HAVE_GAME_KEYS
    rb->lcd_putsxy(2, LCD_HEIGHT - 2 * HINT_STRIP_LINE, "Down=shield Menu=hit");
#else
    rb->lcd_putsxy(2, LCD_HEIGHT - 2 * HINT_STRIP_LINE, "Down=shield  Sel=hit");
#endif
    char keys[24];
    rb->lcd_putsxy(2, LCD_HEIGHT - HINT_STRIP_LINE, menu_key_words("Hold Sel+Up=menu", keys, sizeof(keys)));
    rb->lcd_setfont(FONT_UI);
}
#endif

static void present(void)
{
    draw_arena(game_screen(&game), true);
    rb->lcd_set_foreground(LCD_BLACK);
    rb->lcd_fillrect(0, ARENA_Y + VIEW_H, LCD_WIDTH, SCREEN_H - ARENA_Y - VIEW_H);
    hud();
    update_screen();
}

static void banner(const char *s)
{
    int w;
    rb->lcd_getstringsize(s, &w, NULL);
    draw_arena(game_screen(&game), true);
    rb->lcd_set_foreground(LCD_WHITE);
#ifndef HAVE_ONSCREEN_PAD   /* there on black: the sky is light */
    rb->lcd_set_drawmode(DRMODE_FG);
#endif
    rb->lcd_putsxy((LCD_WIDTH - w) / 2, ARENA_Y + VIEW_H * 5 / 12, s);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    update_screen();
}

enum fight_result { FIGHT_PAUSE, FIGHT_OVER, FIGHT_LEAVE, FIGHT_USB };

static enum fight_result fight(void)
{
#ifndef HAVE_ONSCREEN_PAD
    long pause_since = -1;
#endif
    long next = *rb->current_tick;

    present();
#ifdef HAVE_PAD_BUTTONS
    unsigned pad_held = 0;
#endif
    for (;;) {
        struct input in = { 0 };
        long ev;

        while ((ev = rb->button_get(false)) != BUTTON_NONE) {
#ifdef HAVE_ONSCREEN_PAD
            if (!IS_SYSEVENT(ev)) {
                unsigned pressed = pad_pressed(&pad_held, ev);
                if (ev & BUTTON_REL)
                    continue;
                if (pressed & (BUTTON_PAD_B | BUTTON_PAD_UP))
                    in.jump = true;
                if ((pressed | (ev & BUTTON_REPEAT ? ev : 0)) & BUTTON_PAD_A)
                    in.attack = true;   /* held: keeps shooting */
                if (pressed & BUTTON_PAD_MENU)
                    return FIGHT_PAUSE;
                if (pressed & BUTTON_PAD_HOME)
                    return FIGHT_LEAVE;
            }
#else
            if (ev == SYS_POWEROFF)
                continue; /* SELECT is the attack key: do not power off */
#ifdef TS17_LARK
            /* UP+SELECT can't be pressed on the TS17: a tap of on/off */
            if (ev == (BUTTON_POWER | BUTTON_REL))
                return FIGHT_PAUSE;
#endif
            if (ev == BUTTON_UP)
                in.jump = true;
            else if (ev == BUTTON_SELECT || ev == (BUTTON_SELECT | BUTTON_REPEAT))
                in.attack = true;
#ifdef HAVE_PAD_BUTTONS
            /* game controller: A shoots (held: keeps shooting), B jumps,
             * Options or PS pauses; a press carries every held button */
            else if (ev & BUTTON_PAD_ALL) {
                long pad = ev & BUTTON_PAD_ALL, pressed = 0;
                if (ev & BUTTON_REL) {
                    pad_held &= ~pad;
                } else {
                    if (!(ev & BUTTON_REPEAT)) {
                        pressed = pad & ~pad_held;
                        pad_held = pad;
                    }
                    if (pad & BUTTON_PAD_A)
                        in.attack = true;
                }
                if (pressed & BUTTON_PAD_B)
                    in.jump = true;
                if (pressed & (BUTTON_PAD_MENU | BUTTON_PAD_HOME))
                    return FIGHT_PAUSE;
            }
#endif
#endif /* HAVE_ONSCREEN_PAD */
            else if (rb->default_event_handler(ev) == SYS_USB_CONNECTED)
                return FIGHT_USB;
        }
        int st = rb->button_status();
#ifdef HAVE_ONSCREEN_PAD
        in.left = st & BUTTON_PAD_LEFT;
        in.right = st & BUTTON_PAD_RIGHT;
        in.down = st & BUTTON_PAD_DOWN;
#else
        in.left = st & BUTTON_LEFT;
        in.right = st & BUTTON_RIGHT;
        in.down = st & BUTTON_DOWN;
        if (!((st & BUTTON_UP) && (st & BUTTON_SELECT)))
            pause_since = -1;
        else if (pause_since < 0)
            pause_since = *rb->current_tick;
        else if (*rb->current_tick - pause_since >= PAUSE_TICKS)
            return FIGHT_PAUSE;
#endif

        game_step(&game, &in);
        if (game.winner >= 0)
            return FIGHT_OVER;
        present();

        next += FRAME_TICKS;
        long now = *rb->current_tick;
        if (next > now)
            rb->sleep(next - now);
        else
            next = now; /* fell behind: do not race to catch up */
    }
}

static void new_fight(void)
{
    static const char *const count[] = { "3", "2", "1", "FIGHT!" };
    static unsigned seed;
    int map = cfg.map, diff = cfg.difficulty;
    seed = seed * 1103515245u + (unsigned)*rb->current_tick + 12345u;
    if (map == 2)
        map = (seed >> 16) & 1;
    if (diff == 3)
        diff = ((seed >> 16) >> 1) % 3;
    game_start(&game, map, cfg.character, cfg.opponent, diff);
    fighting = true;
    for (int i = 0; i < 4; i++) {
        banner(count[i]);
        rb->sleep(HZ * 7 / 10);
    }
}

/* Wait for a new press of the attack key. */
static void wait_attack(void)
{
    rb->sleep(HZ);
    rb->button_clear_queue();
#ifdef HAVE_PAD_BUTTONS
    while (rb->button_status() & BUTTON_PAD_A)
        rb->sleep(HZ / 20); /* still shooting: wait for the release */
    rb->button_clear_queue();
#endif
#ifdef HAVE_ONSCREEN_PAD
    const long keys = BUTTON_PAD_A | BUTTON_PAD_MENU | BUTTON_PAD_HOME;
    long ev;
    do {
        ev = rb->button_get(true);
        if (IS_SYSEVENT(ev))
            rb->default_event_handler(ev);
    } while (IS_SYSEVENT(ev) || !(ev & keys));
#else
    while (rb->button_get(true) != BUTTON_SELECT)
#ifdef HAVE_PAD_BUTTONS
        if (rb->button_status() & BUTTON_PAD_A)
            break;
#else
        ;
#endif
#endif
}

static void game_over(void)
{
#ifdef HAVE_ONSCREEN_PAD
    const char *prompt = "Press A";
    int w, h;
    rb->lcd_getstringsize(prompt, &w, &h);
    int x = (LCD_WIDTH - w) / 2, y = (ARENA_Y + VIEW_H + SCREEN_H - h) / 2;
#else
#ifdef HAVE_GAME_KEYS
    const char *prompt = "Press Menu";
#else
    const char *prompt = "Press SELECT";
#endif
    int x = 8, y = ARENA_Y + VIEW_H + 10;
#endif
    rb->lcd_clear_display();
    draw_arena(game.winner == 0 ? SCREEN_WIN : SCREEN_LOSE, false);
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_putsxy(x, y, prompt);
    update_screen();
    fighting = false;
    wait_attack();
}

static void help(void)
{
    show_text("A two-fighter brawl on small platforms. Hit the other "
              "fighter with your shots to knock it off; whoever loses all "
              "three lives first is out.\n"
#ifdef HAVE_ONSCREEN_PAD
              "Left and right on the pad move. B or up jumps. Down raises the "
              "shield: it blocks knockback but you cannot move. A shoots, up "
              "to three shots at once.\n"
              PAD_HELP_MENU "\n" PAD_HELP_LEAVE);
#elif defined(HAVE_GAME_KEYS)
              "LEFT and RIGHT move, UP or Back jumps, DOWN "
              "raises the shield (it blocks knockback but you cannot move), "
              "Menu shoots, up to three shots at once. Hold Center for the "
              "pause menu.");
#else
              "LEFT and RIGHT move, UP jumps, DOWN "
              "raises the shield (it blocks knockback but you cannot move), "
              "SELECT shoots, up to three shots at once. Hold SELECT and UP "
              "together for a second (1000 ms) for the pause menu.");
#endif
}

static void about(void)
{
    show_text("RUMBLO 0.1\nby Techcrafter\n"
              "github.com/Techcrafter/RUMBLO\n"
              "License: LGPL-3.0 (full text: LICENSE.txt in " LICENSES_DIR " games/rumblo/). "
              "Art by the author, same license.\n"
              "Rockbox port for the YP3 player.");
}

static void settings(void)
{
    MENUITEM_STRINGLIST(m, "Settings", NULL, "Arena", "Your fighter",
                        "Opponent", "Difficulty");
    int sel = 0;
    for (;;) {
        switch (rb->do_menu(&m, &sel, NULL, false)) {
        case 0:
            rb->set_option("Arena", &cfg.map, RB_INT, map_names, 3, NULL);
            break;
        case 1:
            rb->set_option("Your fighter", &cfg.character, RB_INT, char_names, 2, NULL);
            break;
        case 2:
            rb->set_option("Opponent", &cfg.opponent, RB_INT, char_names, 2, NULL);
            break;
        case 3:
            rb->set_option("Difficulty", &cfg.difficulty, RB_INT, diff_names, 4, NULL);
            break;
        default:
            return;
        }
    }
}

enum { M_START, M_NEW, M_SETTINGS, M_HELP, M_ABOUT, M_PLAYBACK, M_QUIT };

enum plugin_status plugin_start(const void *parameter)
{
    MENUITEM_STRINGLIST(m, "RUMBLO", NULL, "Start Fight", "New Fight",
                        "Settings", "Help", "About", "Playback Control", "Quit");
    int sel = 0;
    bool usb = false;
    (void)parameter;

#ifdef HAVE_ONSCREEN_PAD
    if (!pad_game_begin(ONSCREEN_PAD_CANVAS_H))
        return PLUGIN_ERROR;
    pad_game_home_waits_for(&fighting);
    pad_full_ui_begin();
#endif
    rb->lcd_set_viewport(NULL);
    rb->lcd_set_backdrop(NULL);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_setfont(FONT_SYSFIXED);
    view_init(pack);
    backlight_ignore_timeout();

    for (;;) {
        int r = plugin_do_menu(&m, &sel, NULL, false);
        bool run = false;
        if (r == GO_TO_PREVIOUS)    /* Back: to the fight, or out if none runs */
            r = fighting ? M_START : M_QUIT;
        switch (r) {
        case M_NEW:
            fighting = false;
            /* fall through */
        case M_START:
            run = true;
            break;
        case M_SETTINGS: settings(); break;
        case M_HELP: help(); break;
        case M_ABOUT: about(); break;
        case M_PLAYBACK:
            if (playback_control(NULL))
                usb = true;
            break;
        case MENU_ATTACHED_USB:
            usb = true;
            break;
        case M_QUIT:
            goto done;
        }
        if (usb)
            goto done;
        if (run) {
#ifdef HAVE_ONSCREEN_PAD
            pad_full_ui_end();
            rb->lcd_setfont(FONT_UI);
            rb->lcd_set_background(LCD_BLACK);
#endif
            rb->lcd_clear_display();
            if (!fighting)
                new_fight();
            switch (fight()) {
            case FIGHT_OVER:
                game_over();
                break;
            case FIGHT_USB:
                usb = true;
                goto done;
            case FIGHT_LEAVE:
                goto done;
            default:
                break;
            }
            rb->button_clear_queue();
#ifdef HAVE_ONSCREEN_PAD
            pad_full_ui_begin();
#endif
        }
    }
done:
    backlight_use_settings();
#ifdef HAVE_ONSCREEN_PAD
    pad_game_end();
#endif
    return usb ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
}
