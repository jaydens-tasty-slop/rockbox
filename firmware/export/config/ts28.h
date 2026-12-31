/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * TS28: Actions Lark SoC (chip ID 0x2351, Cortex-M4F, as the TS17), 4 MiB
 * SPI NOR run in place, 4 MiB PSRAM, 240x320 colour touch panel, six keys,
 * speaker and headphone jack, Bluetooth, FM radio.
 * A Tengsen player: what it shares with the TS17 is config/tengsen.h,
 * included at the end. Code: firmware/target/arm/lark/ (SoC),
 * tengsen/ (the family), tengsen/ts28/ (this player).
 *
 * Board facts come from the Lark clean room (L-F-nnnn, scope "board: TS28")
 * or from measurement, not a schematic; GUESS marks a value neither has
 * settled. A TS17 board fact is not a TS28 fact.
 */
#define MODEL_NAME   "TS28 (experimental)"
#define MODEL_NUMBER 253

#define BOOTFILE_EXT "ts28"

#ifdef SIMULATOR
/* The player's buffer heap (audiobuffer to audiobufend, the PSRAM after the
 * core's data: lark/app-lark.lds), not MEMORYSIZE's 3 MiB: the simulator
 * runs short of buffer where the player does (a theme's load shrinking the
 * audio buffer) */
#define TARGET_SIMULATOR_HEAP_SIZE (1518 * 1024)
#endif

/* Six keys, five on the PMU's ADC ladder and the on/off key (measured
 * 2026-11-18), and the touchscreen (button-target.h) */
#define CONFIG_KEYPAD TS28_PAD
#define HAVE_TOUCHSCREEN
/* The on-screen game pad's BUTTON_PAD_* codes (button-target.h) */
#define HAVE_PAD_BUTTONS
#define HAVE_BUTTON_DATA
/* The keyboard's characters tapped directly, with OK, Del and Cancel
 * below (its 3x3 grid mode drew none: no way to accept a name) */
#define HAVE_KBD_POINT_MODE
#define HAVE_VOLUME_IN_LIST
/* key_text(): the keymap's words for Home */
#define HAVE_KEY_TEXT
/* the touch-first rewrites of stock plugins (apps/plugins/clockapp, ...)
 * replace the stock ones */
#define HAVE_MODERN_PLUGINS

/* 240x320 portrait (L-F-0027) */
#define LCD_WIDTH       240
#define LCD_HEIGHT      320
#define LCD_DPI         160     /* a ~2.5" panel (the user's intake) */
/* px a fingertip's contact sits below its aim (touchscreen_finger_y()):
 * the user's taps on the calibration crosses, 2026-12-11, ~2 mm */
#define TOUCHSCREEN_FINGER_OFFSET 13
/* Its part tracks two fingers at once, each with an id (the user's
 * fingers, 2026-11-20): touchscreen_read_points(), for the on-screen pad */
#define TOUCHSCREEN_POINTS      2
/* A d-pad and keys drawn under games that need buttons; a finger on them
 * presses BUTTON_PAD_* (drivers/onscreen_pad.c) */
#define HAVE_ONSCREEN_PAD
/* the tallest game canvas the pad's layout leaves */
#define ONSCREEN_PAD_CANVAS_H 205
#define SIMULATOR_TARGET_DPI    /* the simulator's too: its touch slop, edges and
                                 * list rows are the player's (config/sim.h) */

/* The touch UI's enhancements. A build with TOUCH_VANILLA (EXTRA_DEFINES)
 * leaves them out, to show the difference: stock Rockbox's touch, keys and
 * themes. No release is built with it */
#ifndef TOUCH_VANILLA
#define HAVE_UI_TRANSITIONS     /* animated screen changes (lcd-tengsen.c, the
                                 * simulator's lcd-bitmap.c) */
#define HAVE_MODERN_KEYBOARD    /* a phone's keyboard (keyboard_modern.c) */
#define HAVE_TOUCH_FLING        /* lists track the finger and coast, the EQ's sliders
                                 * follow it (button-ts28.c, the simulator's
                                 * button-sdl.c, time the touch reports) */
/* Power as a phone's: a press locks the keys with the screen out, the
 * next unlocks and lights it (action.c) */
#define HAVE_KEYLOCK_SCREEN_OFF
/* Glyphs cached per skin font (%Fl without a count; 256 otherwise, up to
 * 60 KB a font, and big themes load 5 to 8): the alphabet and more. A glyph
 * may then come from the card while text is drawn, so the UI and scroll
 * threads take a lock (font.h) */
#define TARGET_SKIN_FONT_GLYPHS 96
#define HAVE_FONT_TEXT_LOCK
/* font.c: characters the current font lacks come from /.rockbox/fallback.fnt
 * (buildzip.pl puts it there), in 16 KB of heap from the boot on */
#define HAVE_FONT_FALLBACK
#define FONT_FALLBACK_KEEP
/* plugins listed by name, with their own icons, and the ones opened last
 * (apps/plugin_list.h) */
#define HAVE_PLUGIN_INFO
/* skin engine extras: %xl(...,over), rounded popups, "accent color" */
#define HAVE_SKIN_FX
/* the theme of a first boot and of a settings reset (settings.c):
 * .rockbox/themes/cabbiev3.cfg, one of the card build's touch themes
 * (Rockbox's own look, its colours tuned for this panel) */
#define DEFAULT_THEME "cabbiev3"
#endif
#define TENGSEN_SEND_BUFFER     /* big LCD updates go from a copy (lcd-tengsen.c) */
#define TENGSEN_SLOW_DISPLAY_ON /* the first write ~120 ms after display-on (same) */

/* Album art, JPEG or BMP, scaled to the theme's box */
#define HAVE_ALBUMART
#define HAVE_BMP_SCALING
#define HAVE_JPEG

/* Audio: the DAC's output stage, connected (audiohw-lark.c; Lark fact
 * L-F-0035; the headphones play the soak's tone whole with it, on Line In,
 * 2026-11-19). A speaker whose amplifier the jack
 * doesn't cut (audio-ts28.c): "auto", off while headphones are in, is the
 * speaker setting's default. */
#define LARK_DAC_A0_CONNECTED 0x00e703dfu
#define LARK_DAC_A1_CONNECTED 0x000b0000u
#ifndef SIMULATOR
#define HAVE_SPEAKER
#define HAVE_HEADPHONE_DETECTION
#define DEFAULT_SPEAKER_MODE 2
#endif

/* FM (config/tengsen.h): the antenna on LNAP, as the TS17's (GUESS). The
 * tuner and the mic (the INPUT0 pair, L-F-0050, as the TS17's) come in
 * through the ADC (audio-tengsen.c), recorded at 44.1 kHz (capture-lark.c) */
#define RDA5802_SYSCONFIG2_INIT 0x868F
#define INPUT_SRC_CAPS (SRC_CAP_MIC | SRC_CAP_FMRADIO)
#define HAVE_RECORDING
#define REC_SAMPR_CAPS SAMPR_CAP_44
#define REC_FREQ_DEFAULT REC_FREQ_44
#define REC_SAMPR_DEFAULT SAMPR_44
/* The heap holds ~750 KB free (measured), not the 2.2 MB upstream's
 * buffers want at this memory size: the small PCM and stream buffers, the
 * rest for encoded data (~650 KB, ~3.5 s of WAV), and recording refused
 * when a theme left too little (recorder/pcm_record.c) */
#define PCMREC_LOWMEM

#define BATTERY_CAPACITY_DEFAULT 300    /* GUESS: not yet known */
#define BATTERY_CAPACITY_MIN     300
#define BATTERY_CAPACITY_MAX     300
#define BATTERY_CAPACITY_INC     0

#define USB_PRODUCT_ID 0x0003   /* pid.codes test ID */

/* This player's pads, beside the family's (config/tengsen.h has the rules) */
#define TS28_PADS(X) \
    X(PIN_TOUCH_INT,   26, KEYS)        /* low: a touch report waits: L-F-0032, measured */ \
    X(PIN_TOUCH_RESET, 27, KEYS)        /* low: the touch part held in reset: L-F-0032 */ \
    X(PIN_AMP,         54, AUDIO)       /* high: the speaker's amplifier on: L-F-0034, heard */ \
    X(PIN_PHONES,      63, KEYS)        /* low: a plug in the jack, high without: L-F-0034, measured (the speaker takes over when it is pulled) */
#define LARK_BOARD_PADS(X) TENGSEN_PADS(X) TS28_PADS(X)

/* The Lark chip code's switches, from this player's build switches */
#ifdef TS28_DEV
#define LARK_DEV
#define HAVE_THREAD_CPU_ACCOUNTING  /* the dev shell's `load` */
#define DEV_CARD_DIR "/ts28test"    /* the dev shell's files on the card */
#ifndef TOUCH_VANILLA
/* a moving list's rows move with the panel's own scroll (lcd_vscroll()): a
 * frame draws and sends only the rows that come in, over a backdrop too where
 * that is one colour behind them. Off until the dev shell's `vscroll 1` or the
 * Debug menu's "List scrolling" */
#define HAVE_LCD_VSCROLL
#define LCD_VSCROLL_PLAIN_BACKDROP
#define LCD_VSCROLL_PACED           /* lcd_vscroll() by 0 rows waits a refresh */
#define HAVE_LCD_VSCROLL_SWITCH
#define LCD_VSCROLL_WAY 0           /* after a boot (lcd.h) */
#define HAVE_PLUGIN_VSCROLL         /* the same for the apps' lists (lib/ui) */
#endif
#endif
#ifdef TS28_RECOVERY_WATCHDOG
#define LARK_RECOVERY_WATCHDOG
#endif
/* system_reboot_recovery(): into USB download mode, also on the host's USB
 * request (usb_core.c), so a flasher needs no key chord. The player only:
 * the simulator has no download mode. */
#ifndef SIMULATOR
#define HAVE_REBOOT_RECOVERY
#endif

/* Bluetooth: the SoC's controller (bt-lark.c) under Rockbox's host stack,
 * as on the TS17. Its patch is a file in stock's file store, its address
 * a stock setting (BT_MAC, L-F-0018); both stay in NOR beside our image
 * (stockfs-lark.c), read through a window onto LARK_WINDOW_NOR. The
 * partitions are the TS28's own (L-F-0012). */
#define HAVE_BLUETOOTH
#define BT_LOCAL_NAME "Rockbox TS28"
#define LARK_WINDOW_NOR         0x1bb000    /* to 0x3bb000 */
#define LARK_STOCK_SDFS         0x1bb000    /* the first resource file store */
#define LARK_STOCK_NVRAM_USER   0x327000    /* 0x2000, user settings; searched first */
#define LARK_STOCK_NVRAM_FAC_RW 0x325000    /* 0x2000, factory settings 2 */
#define LARK_STOCK_NVRAM_FAC    0x324000    /* 0x1000, factory settings 1 */

#include "tengsen.h"
