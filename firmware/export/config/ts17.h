/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * TS17 ("HiFi Player W1"): Actions Lark SoC (chip ID 0x2351, Cortex-M4F),
 * ~505 KiB SRAM in six blocks, 4 MiB SPI NOR run in place through a 32 KiB
 * cache, ~30 GB card, colour LCD, five-way ring plus volume keys and a power
 * switch, headphone jack (no speaker), Bluetooth, FM radio, microphone.
 * A Tengsen player: what it shares with the TS28 is config/tengsen.h,
 * included at the end. Code: firmware/target/arm/lark/ (SoC),
 * tengsen/ (the family), tengsen/ts17/ (this player).
 *
 * Board facts come from the Lark clean room (L-F-nnnn) or from measurement,
 * not a schematic; GUESS marks a value neither has settled.
 */
#define MODEL_NAME   "TS17 (experimental)"
#define MODEL_NUMBER 254

#define BOOTFILE_EXT "ts17"

/* Same ring and centre as the YP3, so its keymaps and plugin layouts apply;
 * the volume keys also change the volume in lists (keymap-yp3.c) */
#define CONFIG_KEYPAD YP3_PAD
#define HAVE_VOLUME_IN_LIST
/* key_text(): the keymap's words for Home, for the first-boot welcome and
 * plugins' start screens */
#define HAVE_KEY_TEXT

#define LCD_WIDTH       128     /* ST7735-type panel */
#define LCD_HEIGHT      160
#define LCD_DPI         100
#define IRAM_LCDFRAMEBUFFER __attribute__((section(".framebuffer"))) /* SRAM */
/* Yes/no prompts wrap at spaces instead of scrolling: 128 pixels is narrow
 * (yesno.c, as the YP3's) */
#define HAVE_YESNO_WORDWRAP

/* Album art, JPEG or BMP, scaled to the theme's box */
#define HAVE_ALBUMART
#define HAVE_BMP_SCALING
#define HAVE_JPEG

/* Database: at 4 MiB there is no dircache nor RAM database for the commit
 * to borrow, so without this it waits for the next boot. As on the YP3,
 * Initialize Now and Update Now build in the foreground (playback stops)
 * and commit at once, and a folder holding a database.ignore is skipped
 * whole (tagcache.c) */
#define TAGCACHE_LOWMEM
/* Threads are not preempted: directory scans and sorts, whole-FAT counts
 * and MP3 sync searches yield as they go rather than hold the CPU longer
 * than the PCM ring (about a second) lasts */
#define HAVE_FS_SCAN_YIELD
/* Rockbox Info's OK redraws with the free count kept since mount: a recount
 * reads the whole FAT, which on a large card freezes the UI and starves
 * playback buffering */
#define HAVE_NO_FREE_RECOUNT
/* playback.c: a seek on a track not loaded yet ends seek mode, or PCM stays
 * paused for good (as the YP3's) */
#define PLAYBACK_SEEK_UNLOADED_ENDS_FFRW

/* Audio: stock's speaker-amplifier pin, GPIO54, does not affect the
 * headphone output and is left alone. No headphone detect: GPIO63, the only
 * candidate input (from stock firmware), stays high with the jack empty or
 * full. The DAC's output stage, connected (audiohw-lark.c): */
#define LARK_DAC_A0_CONNECTED 0x00e78fdfu
#define LARK_DAC_A1_CONNECTED 0x00030000u
/* Recording and the radio's audio: the ADC at 44.1 kHz (capture-lark.c),
 * the mic and the tuner's inputs in audio-tengsen.c */
#define INPUT_SRC_CAPS (SRC_CAP_MIC | SRC_CAP_FMRADIO)
#define HAVE_RECORDING
#define REC_SAMPR_CAPS SAMPR_CAP_44
#define REC_FREQ_DEFAULT REC_FREQ_44
#define REC_SAMPR_DEFAULT SAMPR_44

/* FM (config/tengsen.h): the antenna is on LNAP (RSSI 24 there against
 * 1-2 on LNAN or none, 2026-11-05) */
#define RDA5802_SYSCONFIG2_INIT 0x868F

/* Bluetooth: the SoC's controller (bt-lark.c) under Rockbox's host stack.
 * Its patch is a file in stock's file store, its address a stock setting;
 * both stay in NOR beside our image (stockfs-lark.c), read through a
 * window onto LARK_WINDOW_NOR. */
#define HAVE_BLUETOOTH
#define BT_LOCAL_NAME "Rockbox TS17"
#define LARK_WINDOW_NOR         0x1bb000    /* to 0x3bb000 */
#define LARK_STOCK_SDFS         0x1bb000    /* fw0_sdfs */
#define LARK_STOCK_NVRAM_USER   0x335000    /* 0x2000; searched first */
#define LARK_STOCK_NVRAM_FAC_RW 0x333000    /* 0x2000 */
#define LARK_STOCK_NVRAM_FAC    0x332000    /* 0x1000 */

#define BATTERY_CAPACITY_DEFAULT 300    /* not yet known */
#define BATTERY_CAPACITY_MIN     300
#define BATTERY_CAPACITY_MAX     300
#define BATTERY_CAPACITY_INC     0

#define USB_PRODUCT_ID 0x0002   /* pid.codes test ID */

/* This player's pads, beside the family's (config/tengsen.h has the rules) */
#define TS17_PADS(X) \
    X(PIN_KEY,         27, KEYS)        /* low: Vol+ held (the one GPIO key): L-F-0031, measured */
#define LARK_BOARD_PADS(X) TENGSEN_PADS(X) TS17_PADS(X)

/* The Lark chip code's switches, from this player's build switches */
/* main.c's boot hook runs the first-boot welcome plugin, which returns at
 * once when it has been shown for this release; not in dev builds nor the
 * simulator (as the YP3's) */
#if !defined(TS17_DEV) && !defined(SIMULATOR)
#define AUTOROCK     PLUGIN_APPS_DIR "/welcome.rock"
#define AUTOROCK_ARG "boot"
#endif

#ifdef TS17_DEV
#define LARK_DEV
#define DEV_CARD_DIR "/ts17test"    /* the dev shell's files on the card */
#endif
#ifdef TS17_RECOVERY_WATCHDOG
#define LARK_RECOVERY_WATCHDOG
#ifndef TS17_DEV
/* A release build powers off when anything goes wrong: never download mode
 * unasked, never a reboot into the same fault (system-lark.c) */
#define LARK_FAILSAFE
#endif
#endif

#include "tengsen.h"
