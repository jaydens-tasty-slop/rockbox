/* ArduRogue for Rockbox: display, input, menu and save file.
 * Game code (../src) is unmodified upstream, MPL-2.0; see ../LICENSE.
 *
 * Display: the game draws two 64x64 monochrome panels (map left, status/menus
 * right). They are kept in a 128x64 shadow and drawn in colour, centred on
 * the LCD with a title above and a key legend below.
 * Keys: SELECT click = A (act / confirm), long SELECT or SELECT+LEFT = B
 * (action menu / cancel), hold SELECT+UP for 0.5 s = pause menu (resume /
 * help / quit).
 * On touch players the panels are above the on-screen pad, which has A and B,
 * and Start for the menu.
 * Save: the game's own 1 KiB EEPROM image in games/ardurogue.sav; quitting
 * from the menu saves the run, as does a USB connection. */
#include "plugin.h"
#include "lib/helper.h"
#include "lib/licenses.h"
#include "lib/playback_control.h"
#include "lib/hint_strip.h"
#include "lib/text_screen.h"
#ifdef HAVE_ONSCREEN_PAD
#include "lib/pad_game.h"
#include "lib/pad_keys.h"
#include "lib/shade_scale.h"
#endif
#include <setjmp.h>

#if LCD_WIDTH < 128 || LCD_HEIGHT < 64 || !defined(HAVE_LCD_COLOR)
#error "ArduRogue needs a colour LCD of at least 128x64"
#endif

#define SAVE_PATH PLUGIN_GAMES_DATA_DIR "/ardurogue.sav"
#define PW 128
#define PH 64
#ifdef HAVE_ONSCREEN_PAD
/* the two panels side by side, each half the screen's width */
#define PANEL_SIZE 64
#define VIEW_SIZE (LCD_WIDTH / 2)
#define VIEW_Y ((ONSCREEN_PAD_CANVAS_H - VIEW_SIZE) / 2)
#else
#define X0 ((LCD_WIDTH - PW) / 2)
#define Y0 ((LCD_HEIGHT - PH) / 2 - 4)
#endif

enum { AR_NONE, AR_UP, AR_DOWN, AR_LEFT, AR_RIGHT, AR_A, AR_B, AR_SAVEQUIT,
       AR_ABANDON };

extern void ar_run(void);
extern void ar_load_save(void);

static jmp_buf quit_env;
static bool usb;
static uint8_t shadow[PH / 8][PW]; /* bit y&7 of [y/8][x] */

#ifdef HAVE_ONSCREEN_PAD
static int panel_x;         /* the first column of the panel being drawn */
static int title_x = -1;    /* the title's, drawn alone between the two places,
                             * or -1 for the two panels */

static void panel_row(int y, uint8_t *levels)
{
    const uint8_t *page = shadow[y / 8] + panel_x;
    for(int x = 0; x < PANEL_SIZE; ++x)
        levels[x] = page[x] >> (y % 8) & 1 ? SHADE_LEVELS : 0;
}

static void draw_panel(int x)
{
    static const struct { unsigned char ink[3], paper[3]; } colors[] = {
        { { 120, 230, 130 }, { 12, 20, 14 } },  /* map */
        { { 250, 200, 90 }, { 26, 18, 10 } },   /* text */
    };
    int i = x >= PANEL_SIZE;

    panel_x = x;
    shade_scale_init(PANEL_SIZE, PANEL_SIZE, x * VIEW_SIZE / PANEL_SIZE, VIEW_Y,
                     VIEW_SIZE, VIEW_SIZE);
    shade_scale_colors(colors[i].ink, colors[i].paper);
    shade_scale_draw(panel_row);
}

static void draw_all(void)
{
    if(title_x >= 0)
        draw_panel(title_x);
    else {
        draw_panel(0);
        draw_panel(PANEL_SIZE);
    }
}

static void draw_painted(int x)
{
    int new_title = x % PANEL_SIZE ? x : -1;
    if(new_title != title_x) {
        title_x = new_title;
        rb->lcd_clear_display();
        rb->lcd_update_rect(0, VIEW_Y, LCD_WIDTH, VIEW_SIZE);
    }
    draw_panel(x);
}

static void draw_chrome(void)
{
    rb->lcd_set_background(LCD_BLACK);
    rb->lcd_clear_display();
}
#else
static uint8_t panel[PW];          /* palette of each column: 0 map, 1 text */
static bool sel_down, sel_used;

static const fb_data *pal(void)
{
    static fb_data p[4];
    p[0] = FB_RGBPACK(12, 20, 14);   /* map background */
    p[1] = FB_RGBPACK(120, 230, 130);/* map ink */
    p[2] = FB_RGBPACK(26, 18, 10);   /* text background */
    p[3] = FB_RGBPACK(250, 200, 90); /* text ink */
    return p;
}

static void draw_cols(int c0, int c1)
{
    const fb_data *p = pal();
    fb_data row[PW];
    for(int y = 0; y < PH; ++y) {
        for(int x = c0; x < c1; ++x)
            row[x] = p[panel[x] * 2 + ((shadow[y >> 3][x] >> (y & 7)) & 1)];
        rb->lcd_bitmap(row + c0, X0 + c0, Y0 + y, c1 - c0, 1);
    }
    rb->lcd_update_rect(X0 + c0, Y0, c1 - c0, PH);
}

static void draw_all(void)
{
    draw_cols(0, PW);
}

static void draw_painted(int x)
{
    draw_cols(x, MIN(x + 64, PW));
}

static void draw_chrome(void)
{
    rb->lcd_set_foreground(LCD_RGBPACK(250, 200, 90));
    rb->lcd_set_background(LCD_BLACK);
    rb->lcd_clear_display();
    rb->lcd_putsxy(X0 + 34, Y0 - 16, "ArduRogue");
    rb->lcd_hline(X0, X0 + PW - 1, Y0 - 1);
    rb->lcd_hline(X0, X0 + PW - 1, Y0 + PH);
    rb->lcd_setfont(FONT_SYSFIXED);
    rb->lcd_set_foreground(HINT_STRIP_FG);
    rb->lcd_putsxy(2, LCD_HEIGHT - 3 * HINT_STRIP_LINE, "Sel=A (act/OK)");
    rb->lcd_putsxy(2, LCD_HEIGHT - 2 * HINT_STRIP_LINE, "Hold Sel or Sel+Left=B");
    char keys[24];
    rb->lcd_putsxy(2, LCD_HEIGHT - HINT_STRIP_LINE, menu_key_words("Hold Sel+Up=menu", keys, sizeof(keys)));
    rb->lcd_setfont(FONT_UI);
}
#endif /* HAVE_ONSCREEN_PAD */

static void redraw(void)
{
    draw_chrome();
    draw_all();
    rb->lcd_update();
}

void ar_paint(const uint8_t *b, int offset)
{
    for(int x = 0; x < 64; ++x) {
        int dx = offset + x;
        if(dx >= PW)
            break;
#ifndef HAVE_ONSCREEN_PAD
        panel[dx] = offset >= 64 ? 1 : 0;
#endif
        for(int page = 0; page < PH / 8; ++page)
            shadow[page][dx] = b[page * 64 + x];
    }
    draw_painted(offset);
}

#ifdef HAVE_PAD_BUTTONS
static unsigned pad_prev; /* game controller or pad buttons already down */
#endif

void ar_wait(void)
{
    rb->sleep(HZ / 20);
    rb->button_clear_queue();
#ifdef HAVE_PAD_BUTTONS
#ifdef HAVE_ONSCREEN_PAD
    pad_prev = rb->button_status();
#else
    pad_prev = rb->button_status() & BUTTON_PAD_ALL; /* releases cleared too */
#endif
#endif
}

unsigned ar_seed(void)
{
    return (unsigned)(*rb->current_tick * 2654435761u) ^ (unsigned)rb->get_time()->tm_sec;
}

void ar_file_load(uint8_t *p, int n)
{
    int fd = rb->open(SAVE_PATH, O_RDONLY);
    rb->memset(p, 0, n);
    if(fd >= 0) {
        rb->read(fd, p, n);
        rb->close(fd);
    }
}

void ar_file_store(const uint8_t *p, int n)
{
    int fd = rb->open(SAVE_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if(fd < 0) {
        rb->splash(HZ * 2, "Cannot write save file");
        return;
    }
    rb->write(fd, p, n);
    rb->close(fd);
}

void ar_quit(void)
{
    longjmp(quit_env, 1);
}

static void show_text(const char *text)
{
    if(usb)
        return;
    rb->lcd_set_foreground(LCD_WHITE);
    rb->lcd_set_background(LCD_BLACK);
    usb = text_screen(text);
}

#ifdef HAVE_ONSCREEN_PAD
static void help(void)
{
    show_text("Move with the pad's directions; walking into a monster "
        "attacks it. A repeats the last action and confirms. B opens the "
        "action menu (use, drop, throw, shoot, wait, save) and cancels.\n\n"
        "Descend the stairs, find the Amulet of Yendor and return to the "
        "surface.\n\n" PAD_HELP_MENU "\n\n"
        "The power sign on the pad saves the run and "
        "leaves; a saved run can be loaded once, so save again.");
}
#else
static void help(void)
{
    show_text("Move with the D-pad (bumping attacks). SELECT = A: "
        "repeat last action, confirm. Hold SELECT or SELECT+LEFT = B: "
        "action menu (use, drop, throw, shoot, wait, save), cancel.");
    show_text("Hold SELECT+UP for 0.5 s: this menu. Save and Quit "
        "keeps your run; it is deleted when loaded, so save again before "
        "leaving. Descend the stairs, find the Amulet of Yendor, return "
        "to the surface.");
}
#endif

static void about(void)
{
    show_text("ArduRogue by Tiberius Brown.\n"
        "github.com/ tiberiusbrown/ ardurogue\n\nLicense: MPL-2.0 (full text: "
        "LICENSE.txt in " LICENSES_DIR " games/ardurogue/).\n\n"
        "Rockbox port for the YP3 player.");
}

/* Native start / pause menu. Returns AR_NONE to play, else a quit code. */
static int menu(bool paused)
{
    MENUITEM_STRINGLIST(m, "ArduRogue", NULL, "Play / Resume", "Help",
                        "About", "Playback Control", "Save and Quit",
                        "Quit without Saving");
    int selected = 0, ret = AR_NONE;
    bool done = false;
#ifdef HAVE_ONSCREEN_PAD
    pad_full_ui_begin();
#endif
    while(!done) {
        switch(rb->do_menu(&m, &selected, NULL, false)) {
        case 0: done = true; break;
        case 1: help(); break;
        case 2: about(); break;
        case 3: playback_control(NULL); break;
        case 4: ret = AR_SAVEQUIT; done = true; break;
        case 5: ret = AR_ABANDON; done = true; break;
        case MENU_ATTACHED_USB:
            usb = true;
            ret = AR_SAVEQUIT;
            done = true;
            break;
        default: /* cancel: back to the game, if there is one */
            ret = paused ? AR_NONE : AR_ABANDON;
            done = true;
            break;
        }
        if(usb && !done) {  /* connected in a text above */
            ret = AR_SAVEQUIT;
            done = true;
        }
    }
#ifdef HAVE_ONSCREEN_PAD
    pad_full_ui_end();
#else
    sel_down = sel_used = false;
#endif
    redraw();
    rb->button_clear_queue();
    return ret;
}

#ifdef HAVE_ONSCREEN_PAD
int ar_wait_btn(void)
{
    static const struct { unsigned key; int code; } dirs[] = {
        { BUTTON_PAD_UP, AR_UP },     { BUTTON_PAD_DOWN, AR_DOWN },
        { BUTTON_PAD_LEFT, AR_LEFT }, { BUTTON_PAD_RIGHT, AR_RIGHT },
    };
    for(;;) {
        int ev = rb->button_get_w_tmo(HZ);
        if(ev == BUTTON_NONE)
            continue;
        if(rb->default_event_handler(ev) == SYS_USB_CONNECTED) {
            usb = true;
            return AR_SAVEQUIT;
        }
        if(IS_SYSEVENT(ev))
            continue;
        unsigned fresh = pad_pressed(&pad_prev, ev);
        if(ev & BUTTON_REL)
            continue;
        /* walk on while a direction is held */
        unsigned keys = ev & ~BUTTON_REPEAT;
        if(fresh & BUTTON_PAD_HOME)
            return AR_SAVEQUIT;
        if(fresh & BUTTON_PAD_MENU) {
            int r = menu(true);
            pad_prev = rb->button_status();
            if(r != AR_NONE)
                return r;
            continue;
        }
        if(fresh & BUTTON_PAD_A)
            return AR_A;
        if(fresh & BUTTON_PAD_B)
            return AR_B;
        unsigned walk = ev & BUTTON_REPEAT ? keys : fresh;
        for(unsigned i = 0; i < ARRAYLEN(dirs); ++i)
            if(walk & dirs[i].key)
                return dirs[i].code;
    }
}
#else
/* The pause gesture: SELECT and UP held together for half a second. */
static bool menu_held(void)
{
    long end = *rb->current_tick + HZ / 2;
    while(TIME_BEFORE(*rb->current_tick, end)) {
        if((rb->button_status() & (BUTTON_SELECT | BUTTON_UP))
                != (BUTTON_SELECT | BUTTON_UP))
            return false;
        rb->sleep(HZ / 50);
    }
    return true;
}


int ar_wait_btn(void)
{
    for(;;) {
        int ev = rb->button_get_w_tmo(HZ);
        unsigned base = ev & ~(BUTTON_REL | BUTTON_REPEAT);
        if(ev == BUTTON_NONE)
            continue;
#ifdef HAVE_PAD_BUTTONS
        /* Game controller: A is the A button, B the B button (long press
           or chord on the keys), Options or PS opens the menu. An event
           carries every button held: act on new presses only. */
        if(!(ev & SYS_EVENT)) {
            unsigned pad = ev & BUTTON_PAD_ALL, fresh = 0;
            if(ev & BUTTON_REL)
                pad_prev &= ~pad;
            else {
                fresh = pad & ~pad_prev;
                pad_prev = pad;
            }
            if(fresh & BUTTON_PAD_A)
                return AR_A;
            if(fresh & BUTTON_PAD_B)
                return AR_B;
            if(fresh & (BUTTON_PAD_MENU | BUTTON_PAD_HOME)) {
                int r = menu(true);
                pad_prev = rb->button_status() & BUTTON_PAD_ALL;
                if(r != AR_NONE)
                    return r;
                continue;
            }
            base &= ~BUTTON_PAD_ALL; /* the keys held with it */
        }
#endif
#ifdef TS17_LARK
        /* The TS17's ring and centre share one ladder, so no chord of them
           can be pressed: vol+ is A, the centre is B, and a tap of on/off
           opens the menu. */
        if(ev == BUTTON_VOL_UP)
            return AR_A;
        if(ev == BUTTON_SELECT)
            return AR_B;
        if(ev == (BUTTON_POWER | BUTTON_REL)) {
            int r = menu(true);
            if(r != AR_NONE)
                return r;
            continue;
        }
        if(!(ev & SYS_EVENT) && (base & (BUTTON_SELECT | BUTTON_VOL_UP |
                                         BUTTON_POWER)))
            continue; /* their releases and repeats */
#endif
        if(ev & BUTTON_REL) {
            bool act = sel_down && !sel_used;
            if(sel_down && !(rb->button_status() & BUTTON_SELECT))
                sel_down = false;
            if(act && !sel_down)
                return AR_A;
            continue;
        }
        if(base & BUTTON_SELECT) {
            if(!(ev & BUTTON_REPEAT) && base == BUTTON_SELECT) {
                sel_down = true;
                sel_used = false;
            } else if(base == BUTTON_SELECT) { /* long press */
                if(!sel_used) {
                    sel_used = true;
                    return AR_B;
                }
            } else if(!(ev & BUTTON_REPEAT)) { /* chord */
                sel_used = true;
                if(base & BUTTON_LEFT)
                    return AR_B;
                if((base & BUTTON_UP) && menu_held()) {
                    int r = menu(true);
                    if(r != AR_NONE)
                        return r;
                }
            }
            continue;
        }
        switch(base) {
        case BUTTON_UP: return AR_UP;
        case BUTTON_DOWN: return AR_DOWN;
        case BUTTON_LEFT: return AR_LEFT;
        case BUTTON_RIGHT: return AR_RIGHT;
        default:
            if(rb->default_event_handler(ev) == SYS_USB_CONNECTED) {
                usb = true;
                return AR_SAVEQUIT;
            }
        }
    }
}

#endif /* HAVE_ONSCREEN_PAD */

enum plugin_status plugin_start(const void *parameter)
{
    (void)parameter;
#ifdef HAVE_ONSCREEN_PAD
    if(!pad_game_begin(ONSCREEN_PAD_CANVAS_H))
        return PLUGIN_ERROR;
#endif
    rb->lcd_set_viewport(NULL);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    backlight_ignore_timeout();
#ifndef HAVE_ONSCREEN_PAD
    rb->memset(panel, 0, sizeof(panel));
#endif
    redraw();
    ar_load_save();
    if(menu(false) == AR_NONE && !usb && !setjmp(quit_env))
        ar_run();
    backlight_use_settings();
#ifdef HAVE_ONSCREEN_PAD
    pad_game_end();
#endif
    return usb ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
}
