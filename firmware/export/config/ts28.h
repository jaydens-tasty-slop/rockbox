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
#define HAVE_BUTTON_DATA
/* The keyboard's characters tapped directly, with OK, Del and Cancel
 * below (its 3x3 grid mode drew none: no way to accept a name) */
#define HAVE_KBD_POINT_MODE
#define HAVE_VOLUME_IN_LIST
/* key_text(): the keymap's words for Home, for the first-boot welcome */
#define HAVE_KEY_TEXT

/* 240x320 portrait (L-F-0027) */
#define LCD_WIDTH       240
#define LCD_HEIGHT      320
#define LCD_DPI         160     /* a ~2.5" panel (the user's intake) */
/* px a fingertip's contact sits below its aim (touchscreen_finger_y()):
 * the user's taps on the calibration crosses, 2026-12-11, ~2 mm */
#define TOUCHSCREEN_FINGER_OFFSET 13
#define SIMULATOR_TARGET_DPI    /* the simulator's too: its touch slop, edges and
                                 * list rows are the player's (config/sim.h) */
/* config.cfg changed over USB (an installer's reset of a theme's keys when
 * it switches flavours, a hand edit) loads at once (settings.c), in both
 * flavours */
#define HAVE_USB_SETTINGS_RELOAD

/* The touch UI's enhancements: the release's "enhanced" flavour. A build
 * with TOUCH_VANILLA (EXTRA_DEFINES) leaves them out, for its "vanilla"
 * flavour: stock Rockbox's touch, keys and themes */
#ifndef TOUCH_VANILLA
#define HAVE_UI_TRANSITIONS     /* animated screen changes (lcd-tengsen.c, the
                                 * simulator's lcd-bitmap.c) */
#define HAVE_TOUCH_FLING        /* lists track the finger and coast, the EQ's sliders
                                 * follow it (button-ts28.c, the simulator's
                                 * button-sdl.c, time the touch reports) */
/* Power as a phone's: a press locks the keys with the screen out, the
 * next unlocks and lights it (action.c) */
#define HAVE_KEYLOCK_SCREEN_OFF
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

/* main.c's boot hook runs the first-boot welcome plugin, which returns at
 * once when it has been shown for this release; not in dev builds nor the
 * simulator (as the YP3's) */
#if !defined(TS28_DEV) && !defined(SIMULATOR)
#define AUTOROCK     PLUGIN_APPS_DIR "/welcome.rock"
#define AUTOROCK_ARG "boot"
#endif

/* The Lark chip code's switches, from this player's build switches */
#ifdef TS28_DEV
#define LARK_DEV
#define DEV_CARD_DIR "/ts28test"    /* the dev shell's files on the card */
#endif
#ifdef TS28_RECOVERY_WATCHDOG
#define LARK_RECOVERY_WATCHDOG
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
