/***************************************************************************
 * Tamagotchi P1 emulator for Rockbox (ArduinoGotchi / TamaLIB core).
 *
 * Core (tama/): TamaLIB (C) 2021 Jean-Christophe Rona, via ArduinoGotchi
 * (C) 2022 Gary Kwok. GPL-2.0-or-later, see ../LICENSE. This file is the
 * Rockbox front end, same license.
 *
 * The Tamagotchi ROM is not part of this plugin. Put the P1 ROM (rom.bin,
 * 12288 bytes) in /.rockbox/rocks/games/tamagotchi/.
 *
 * Keys: LEFT, SELECT, RIGHT = the three Tamagotchi buttons A, B, C;
 * holding SELECT+UP for 500 ms opens the menu (SELECT does not count as B
 * while UP is held). SELECT is a game button, so holding it does not
 * power the player off (use the menu: Quit saves the pet).
 * The pet is saved on quit, every 10 minutes and on USB. When it is started
 * again the time that passed is fast-forwarded, up to a limit that can be
 * set in the menu (the original device runs at 32768 Hz, so this is
 * quick but not free).
 *
 * This file is the machine and, for players with keys, its front end; touch
 * players have gotchi_touch.c.
 ***************************************************************************/
#include "plugin.h"
#include "lib/licenses.h"
#include "tama/cpu.h"
#include "tama/hw.h"
#include "gotchi.h"
#include "lib/ui/ui_saved.h"
#ifdef GOTCHI_TOUCH
#include "lib/ui/ui.h"
#define show_message ui_splash      /* a tap ends it */
#else
#define show_message rb->splash     /* the keys' version isn't built on lib/ui */
#include "lib/helper.h"
#include "lib/display_text.h"
#include "lib/playback_control.h"
#include "lib/hint_strip.h"
#endif

#if LCD_WIDTH < 128 || LCD_HEIGHT < 128 || !defined(HAVE_LCD_COLOR)
#error "gotchi needs a colour LCD of at least 128x128"
#endif

#define GOTCHI_DIR  PLUGIN_GAMES_DIR "/tamagotchi"
#define ROM_PATH    GOTCHI_DIR "/rom.bin"
#define SAVE_PATH   GOTCHI_DIR "/state.sav"
#define ROM_BYTES   (ROM_WORDS * 2)

#define SAVE_MAGIC   0x414d4154u /* "TAMA" */
#define SAVE_VERSION 1
#define AUTOSAVE_SECS 600

static u12_t rom[ROM_WORDS];
static uint32_t rom_sum;
static bool emu_ready;

static struct tama_screen screen;
static bool dirty;

static struct gotchi_settings cfg = { 1, 2 };

static const uint32_t catchup_secs[CATCHUP_CHOICES] = {
    0, 600, 3600, 3 * 3600, 8 * 3600
};

struct save_file {
    uint32_t magic, version, rom_sum;
    uint32_t rtc;               /* time of the save, seconds */
    struct gotchi_settings cfg;
    cpu_state_t cpu;
};

/* ---------------------------------------------------------------- sound */

#define BLOCK_FRAMES 256
#define BEEP_AMP 2500

static int16_t pcm[BLOCK_FRAMES * 2];
static volatile uint32_t beep_step; /* phase increment per sample (2^32 = 1 cycle) */
static uint32_t beep_phase;
static uint32_t beep_freq;
static bool beep_open, muted;

static void audio_more(const void **start, size_t *size)
{
    uint32_t phase = beep_phase, step = beep_step;
    for (int i = 0; i < BLOCK_FRAMES; i++) {
        phase += step;
        pcm[2 * i] = pcm[2 * i + 1] = (phase & 0x80000000u) ? BEEP_AMP : -BEEP_AMP;
    }
    beep_phase = phase;
    *start = pcm;
    *size = sizeof(pcm);
}

void gotchi_quiet(void)
{
    if (beep_open)
        rb->mixer_channel_stop(PCM_MIXER_CHAN_BEEP);
    beep_open = false;
}

/* The P1 buzzer is a square wave on the mixer's beep channel. */
static void beep_start(void)
{
    static const struct mixer_play_cbs cbs = { .get_more = audio_more };
    if (beep_open || !cfg.sound || muted || !beep_freq)
        return;
    beep_step = (uint32_t)(((uint64_t)beep_freq << 32) / rb->mixer_get_frequency());
    rb->mixer_channel_set_amplitude(PCM_MIXER_CHAN_BEEP, MIX_AMP_UNITY);
    rb->mixer_channel_play_data(PCM_MIXER_CHAN_BEEP, &cbs, NULL, 0);
    beep_open = true;
}

static void hal_set_frequency(u32_t freq)
{
    beep_freq = freq;
    if (beep_open)
        beep_step = (uint32_t)(((uint64_t)freq << 32) / rb->mixer_get_frequency());
}

static void hal_play_frequency(bool_t en)
{
    if (en)
        beep_start();
    else
        gotchi_quiet();
}

/* -------------------------------------------------------------- display */

static void hal_set_lcd_matrix(u8_t x, u8_t y, bool_t val)
{
    uint32_t bit = 1u << x;
    uint32_t old = screen.row[y];
    screen.row[y] = val ? (old | bit) : (old & ~bit);
    if (screen.row[y] != old)
        dirty = true;
}

static void hal_set_lcd_icon(u8_t icon, bool_t val)
{
    uint8_t old = screen.icon;
    screen.icon = val ? (old | (1u << icon)) : (old & ~(1u << icon));
    if (screen.icon != old)
        dirty = true;
}

static hal_t hal = {
    .set_lcd_matrix = hal_set_lcd_matrix,
    .set_lcd_icon = hal_set_lcd_icon,
    .set_frequency = hal_set_frequency,
    .play_frequency = hal_play_frequency,
};

/* ------------------------------------------------------------ ROM, saves */

static bool load_rom(void)
{
    uint8_t buf[256];
    int fd = rb->open(ROM_PATH, O_RDONLY);
    if (fd < 0)
        return false;
    if (rb->lseek(fd, 0, SEEK_END) != ROM_BYTES) {
        rb->close(fd);
        return false;
    }
    rb->lseek(fd, 0, SEEK_SET);
    rom_sum = 0;
    for (int w = 0; w < ROM_WORDS; w += 128) {
        if (rb->read(fd, buf, sizeof(buf)) != (ssize_t)sizeof(buf)) {
            rb->close(fd);
            return false;
        }
        for (int i = 0; i < 128; i++) {
            /* 12-bit words, big endian in 16 bits */
            rom[w + i] = ((buf[2 * i] << 8) | buf[2 * i + 1]) & 0xfff;
            rom_sum = rom_sum * 31 + rom[w + i];
        }
    }
    rb->close(fd);
    return true;
}

static uint32_t rtc_now(void)
{
    return (uint32_t)rb->mktime(rb->get_time());
}

static struct save_file sv;         /* too big for the stack of some callers */
static struct ui_saved save = {
    .path = SAVE_PATH, .parts = { { &sv, sizeof(sv) } },
};

bool gotchi_save(void)
{
    if (!emu_ready)
        return true;
    rb->memset(&sv, 0, sizeof(sv));
    sv.magic = SAVE_MAGIC;
    sv.version = SAVE_VERSION;
    sv.rom_sum = rom_sum;
    sv.rtc = rtc_now();
    sv.cfg = cfg;
    cpu_get_state(&sv.cpu);
    return ui_saved_store(&save) == UI_FILE_SAVED;
}

/* Returns the seconds since the save, or -1 if there is no usable save. */
static long load_state(void)
{
    long elapsed;
    bool is_read = ui_saved_load(&save);

    if (save.is_unread)
        show_message(HZ * 4, "Your pet can't be read now. Come back later: "
                     "this new one won't be saved");
    if (!is_read || sv.magic != SAVE_MAGIC ||
        sv.version != SAVE_VERSION || sv.rom_sum != rom_sum)
        return -1;
    cfg = sv.cfg;
    if (cfg.catchup < 0 || cfg.catchup >= CATCHUP_CHOICES)
        cfg.catchup = 0;
    cpu_set_state(&sv.cpu);
    elapsed = (long)(rtc_now() - sv.rtc);
    return elapsed < 0 ? 0 : elapsed;
}

/* ------------------------------------------------------------- emulation */

struct gotchi_settings *gotchi_settings(void)
{
    return &cfg;
}

const struct tama_screen *gotchi_screen(void)
{
    return &screen;
}

bool gotchi_changed(void)
{
    bool changed = dirty;

    dirty = false;
    return changed;
}

bool gotchi_ready(void)
{
    return emu_ready;
}

static uint32_t seconds_behind(uint32_t elapsed)
{
    return MIN(elapsed, catchup_secs[cfg.catchup]);
}

bool gotchi_load(uint32_t *behind)
{
    *behind = 0;
    if (!load_rom())
        return false;
    rb->memset(&screen, 0, sizeof(screen));
    g_hal = &hal;
    cpu_init(rom);
    hw_init();
    emu_ready = true;
    long elapsed = load_state();
    if (elapsed >= 0) {
        cpu_refresh_display();
        if (elapsed > 3)
            *behind = seconds_behind(elapsed);
    }
    return true;
}

#ifdef HAVE_KEYLOCK_SCREEN_OFF
uint32_t gotchi_seconds_behind(uint32_t elapsed)
{
    return seconds_behind(elapsed);
}
#endif

bool gotchi_skip_ahead(uint32_t seconds)
{
    muted = true;
    gotchi_quiet();
    emu_ready = !cpu_run(cpu_get_ticks() + seconds * CPU_TICK_HZ);
    muted = false;
    return emu_ready;
}

static struct {
    long last;                  /* the tick it has run to */
    uint32_t target, fraction;
} pace;

void gotchi_resume(void)
{
    pace.last = *rb->current_tick;
    pace.target = cpu_get_ticks();
    pace.fraction = 0;
}

bool gotchi_run(void)
{
    long now = *rb->current_tick;

    pace.fraction += (uint32_t)(now - pace.last) * CPU_TICK_HZ;
    pace.target += pace.fraction / HZ;
    pace.fraction %= HZ;
    pace.last = now;
    emu_ready = !cpu_run(pace.target);
    return emu_ready;
}

void gotchi_press(int button, bool down)
{
    static const button_t buttons[3] = { BTN_LEFT, BTN_MIDDLE, BTN_RIGHT };

    hw_set_button(buttons[button],
                  down ? BTN_STATE_PRESSED : BTN_STATE_RELEASED);
}

void gotchi_release_all(void)
{
    for (int i = 0; i < 3; i++)
        gotchi_press(i, false);
}

void gotchi_new_pet(void)
{
    rb->memset(&screen, 0, sizeof(screen));
    cpu_reset();
    gotchi_release_all();
}

#ifndef GOTCHI_TOUCH
/* ---------------------------------------------- the front end with keys */

static const struct opt_items catchup_names[CATCHUP_CHOICES] = {
    { "Off", -1 }, { "10 minutes", -1 }, { "1 hour", -1 }, { "3 hours", -1 },
    { "8 hours", -1 },
};
static const struct opt_items onoff_names[] = { { "Off", -1 }, { "On", -1 } };

/* the pet's screen fills the width of the player's */
#define PANEL_Y 14
#define PANEL_H 100
#define COL_BEZEL 0x202820

static uint32_t last_rgb = 0xffffffffu;

void gotchi_fill(int x, int y, int w, int h, uint32_t rgb)
{
    if (rgb != last_rgb) {
        rb->lcd_set_foreground(LCD_RGBPACK(rgb >> 16, (rgb >> 8) & 0xff, rgb & 0xff));
        last_rgb = rgb;
    }
    rb->lcd_fillrect(x, y, w, h);
}

static void redraw(void)
{
    static const struct gotchi_layout layout = {
        .y = PANEL_Y, .h = PANEL_H, .dot = 4, .icon = 1,
    };
    int y = PANEL_Y + PANEL_H + 4;
    last_rgb = 0xffffffffu;
    rb->lcd_set_drawmode(DRMODE_SOLID);
    gotchi_fill(0, 0, 128, PANEL_Y, COL_BEZEL);
    gotchi_draw(&screen, &layout);
    gotchi_fill(0, PANEL_Y + PANEL_H, 128, 2, COL_BEZEL);
    rb->lcd_setfont(FONT_SYSFIXED);
    rb->lcd_set_foreground(HINT_STRIP_FG);
    rb->lcd_set_background(LCD_BLACK);
    last_rgb = 0xffffffffu;
    rb->lcd_putsxy(2, y, "Left=A  select");
#ifdef HAVE_GAME_KEYS
    rb->lcd_putsxy(2, y + HINT_STRIP_LINE, "Menu=B  confirm");
    rb->lcd_putsxy(2, y + 2 * HINT_STRIP_LINE, "Back=C  cancel");
#else
    rb->lcd_putsxy(2, y + HINT_STRIP_LINE, "Sel=B  confirm");
    rb->lcd_putsxy(2, y + 2 * HINT_STRIP_LINE, "Right=C  cancel");
#endif
    char keys[24];
    rb->lcd_putsxy(2, y + 3 * HINT_STRIP_LINE, menu_key_words("Hold Sel+Up=menu", keys, sizeof(keys)));
    rb->lcd_update();
    dirty = false;
}

static void save_state(void)
{
    if (!gotchi_save())
        rb->splash(HZ * 2, "The pet may not be saved");
}

static void show_text(const char *text);

/* Fast-forward emulated time (no display, no sound). Any key stops it. */
static bool catch_up(uint32_t seconds)
{
    uint32_t done = 0;
    long shown = 0;
    bool ok = true;

#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(true);
#endif
    while (done < seconds) {
        uint32_t chunk = MIN(seconds - done, (uint32_t)CATCHUP_CHUNK);
        if (!gotchi_skip_ahead(chunk)) {
            ok = false;
            break;
        }
        done += chunk;
        if (*rb->current_tick - shown >= HZ) {
            shown = *rb->current_tick;
            rb->splashf(0, "Catching up: %lu of %lu s (any key stops)",
                        (unsigned long)done, (unsigned long)seconds);
        }
        if (rb->button_get(false) & ~(BUTTON_REL | BUTTON_REPEAT))
            break;
    }
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(false);
#endif
    return ok;
}

static bool emu_start(void)
{
    uint32_t behind;

    if (gotchi_ready())
        return true;
    if (!gotchi_load(&behind)) {
        show_text(NO_ROM_TEXT " This player "
                  "cannot ship it, so copy your own rom.bin (12288 bytes) "
                  "to\n/.rockbox/rocks/games/tamagotchi/rom.bin\nand try "
                  "again.");
        return false;
    }
    if (behind && !catch_up(behind)) {
        show_text(BAD_ROM_TEXT);
        return false;
    }
    return true;
}

enum run_result { RUN_MENU, RUN_USB };

static const int btn_map[3] = { BUTTON_LEFT, BUTTON_SELECT, BUTTON_RIGHT };

#ifdef HAVE_PAD_BUTTONS
/* Game controller: X, A and B press the left, middle and right icon button */
static const int pad_map[3] = { BUTTON_PAD_X, BUTTON_PAD_A, BUTTON_PAD_B };
#endif

static enum run_result run(void)
{
    long last_draw = *rb->current_tick, last_save = last_draw;
    unsigned held = 0;
    long hold_start = 0;

    gotchi_resume();
    redraw();
    for (;;) {
        long ev = rb->button_get_w_tmo(1);
        if (ev != SYS_POWEROFF && rb->default_event_handler(ev) == SYS_USB_CONNECTED)
            return RUN_USB;
#ifdef TS17_LARK
        /* SELECT+UP can't be pressed on the TS17: a tap of on/off */
        if (ev == (BUTTON_POWER | BUTTON_REL))
            return RUN_MENU;
#endif
#ifdef HAVE_PAD_BUTTONS
        if (ev == BUTTON_PAD_MENU || ev == BUTTON_PAD_HOME)
            return RUN_MENU;
#endif

        int st = rb->button_status();
        if ((st & (BUTTON_SELECT | BUTTON_UP)) == (BUTTON_SELECT | BUTTON_UP)) {
            if (!hold_start)
                hold_start = *rb->current_tick;
            else if (TIME_AFTER(*rb->current_tick, hold_start + HZ / 2))
                return RUN_MENU;
            st &= ~BUTTON_SELECT; /* the menu chord is not a B press */
        } else {
            hold_start = 0;
        }
        for (int i = 0; i < 3; i++) {
#ifdef HAVE_PAD_BUTTONS
            bool down = st & (btn_map[i] | pad_map[i]);
#else
            bool down = st & btn_map[i];
#endif
            if (down != !!(held & (1u << i))) {
                held ^= 1u << i;
                gotchi_press(i, down);
            }
        }

        long now = *rb->current_tick;
        if (!gotchi_run()) {
            show_text(BAD_ROM_TEXT);
            return RUN_MENU;
        }

        if (dirty && now - last_draw >= HZ / 12) {
            last_draw = now;
            redraw();
        }
        if (now - last_save >= HZ * AUTOSAVE_SECS) {
            last_save = now;
            save_state();
        }
    }
}

/* ----------------------------------------------------------------- menus */

static void show_text(const char *text)
{
    static char buf[640];
    static char *words[128];
    int n = 0;
    char *p;

    rb->strlcpy(buf, text, sizeof(buf));
    for (p = buf; *p && n < (int)ARRAYLEN(words) - 1;) {
        words[n++] = p;
        while (*p && *p != ' ' && *p != '\n')
            p++;
        if (*p == '\n') {
            *p++ = '\0';
            words[n++] = (char *)""; /* newline */
        } else if (*p) {
            *p++ = '\0';
        }
    }
    rb->lcd_clear_display();
    rb->lcd_setfont(FONT_UI);
    display_text(n, words, NULL, NULL, true);
    rb->lcd_setfont(FONT_SYSFIXED);
}

static void help(void)
{
#ifdef HAVE_GAME_KEYS
#define THREE_KEYS "LEFT, Menu and Back"
#define MENU_KEYS "Center"
#else
#define THREE_KEYS "LEFT, SELECT and RIGHT"
#define MENU_KEYS "SELECT and UP together"
#endif
    show_text(THREE_KEYS " are the three buttons of the "
              "Tamagotchi: A selects an icon, B confirms, C cancels. "
              "First set the clock with B, or the pet will not hatch.\n"
              "Hold " MENU_KEYS " for half a second to open this menu and pause the pet. When you quit "
              "it is saved, and the time away is fast-forwarded next time, "
              "up to the Catch-up limit in Settings.");
}

static void about(void)
{
    show_text("Tamagotchi P1 emulator.\nTamaLIB by Jean-Christophe Rona, "
              "ArduinoGotchi by Gary Kwok.\n"
              "github.com/GaryZ88/ArduinoGotchi\n"
              "License: GPL-2.0 or later (full text: LICENSE.txt in "
              LICENSES_DIR " games/tamagotchi/).\nThe Tamagotchi ROM is not included.\n"
              "Rockbox port for the YP3 player.");
}

static void settings(void)
{
    MENUITEM_STRINGLIST(m, "Settings", NULL, "Sound", "Catch-up limit");
    int sel = 0;
    for (;;) {
        switch (rb->do_menu(&m, &sel, NULL, false)) {
        case 0:
            rb->set_option("Sound", &cfg.sound, RB_BOOL, onoff_names, 2, NULL);
            break;
        case 1:
            rb->set_option("Catch-up limit", &cfg.catchup, RB_INT,
                           catchup_names, CATCHUP_CHOICES, NULL);
            break;
        default:
            return;
        }
    }
}

enum { M_RESUME, M_SETTINGS, M_HELP, M_ABOUT, M_PLAYBACK, M_NEWPET, M_QUIT };

static int menu(bool *usb)
{
    MENUITEM_STRINGLIST(m, "Tamagotchi", NULL, "Start / Resume", "Settings",
                        "Help", "About", "Playback Control", "New Pet",
                        "Save and Quit");
    int sel = 0;
    bool started = false;
    for (;;) {
        int r = plugin_do_menu(&m, &sel, NULL, false);
        if (r == GO_TO_PREVIOUS)    /* Back: to the pet, or out if none runs */
            r = started ? M_RESUME : M_QUIT;
        switch (r) {
        case M_RESUME:
            if (!emu_start())
                break;
            started = true;
            gotchi_release_all();
            if (run() == RUN_USB) {
                *usb = true;
                return M_QUIT;
            }
            gotchi_quiet();
            rb->lcd_clear_display();
            rb->button_clear_queue();
            break;
        case M_SETTINGS: settings(); break;
        case M_HELP: help(); break;
        case M_ABOUT: about(); break;
        case M_PLAYBACK:
            if (playback_control(NULL)) {
                *usb = true;
                return M_QUIT;
            }
            break;
        case M_NEWPET:
            if (gotchi_ready() && rb->yesno_pop("Hatch a new pet?"))
                gotchi_new_pet();
            break;
        case MENU_ATTACHED_USB:
            *usb = true;
            return M_QUIT;
        case M_QUIT:
            return M_QUIT;
        default:
            break;
        }
    }
}

enum plugin_status plugin_start(const void *parameter)
{
    bool usb = false;
    (void)parameter;

    rb->lcd_set_viewport(NULL);
    rb->lcd_set_backdrop(NULL);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_setfont(FONT_SYSFIXED);
    backlight_ignore_timeout();
    menu(&usb);
    save_state();
    gotchi_quiet();
    backlight_use_settings();
    return usb ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
}
#endif /* !GOTCHI_TOUCH */
