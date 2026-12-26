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

/* Album art, JPEG or BMP, scaled to the theme's box */
#define HAVE_ALBUMART
#define HAVE_BMP_SCALING
#define HAVE_JPEG

/* Audio: stock's speaker-amplifier pin, GPIO54, does not affect the
 * headphone output and is left alone. The DAC's output stage, connected
 * (audiohw-lark.c): */
#define LARK_DAC_A0_CONNECTED 0x00e78fdfu
#define LARK_DAC_A1_CONNECTED 0x00030000u
/* Headphone detect: GPIO63 (button-ts17.c) reads low with a plug in once
 * bits 11:8 of its pad are clear; as the boot chain leaves them it reads
 * high with the jack empty or full (measured 2026-12-15) */
#ifndef SIMULATOR
#define HAVE_HEADPHONE_DETECTION
#endif
/* Recording and the radio's audio: the ADC at 44.1 kHz (capture-lark.c),
 * the mic and the tuner's inputs in audio-tengsen.c */
#define INPUT_SRC_CAPS (SRC_CAP_MIC | SRC_CAP_FMRADIO)
#define HAVE_RECORDING
#define REC_SAMPR_CAPS SAMPR_CAP_44
#define REC_FREQ_DEFAULT REC_FREQ_44
#define REC_SAMPR_DEFAULT SAMPR_44
/* mpa.c: a start skip of exactly one frame (encoder delay + decoder latency
 * = 576 or 1152) is used up; upstream keeps it and plays nothing */
#define HAVE_MPA_WHOLE_FRAME_SKIP
/* playback.c: a song waiting for room keeps the codec it has buffered, it was
 * opened again at each try and the one before stayed open */
#define BUFFERED_CODEC_ONCE
/* A seek the codec never took is dropped as it exits (codec_thread.c): run
 * again, it could deadlock with the next seek */
#define CODEC_DROP_UNTAKEN_SEEK
/* file.c: a read or write of exactly one whole sector that is in the file's
 * cache returns its size, not 0 (a 512 byte playlist opened empty) */
#define FILE_CACHED_SECTOR_COUNTS
#define HAVE_FAT_REPAIRS        /* faults of the common FAT code (fat.c) */
#define HAVE_PLUGIN_REPAIRS     /* faults of the common plugins */
/* lib/ogg_skip.c: Opus, Speex and Vorbis step over comments of more than a page
 * (a cover) by the Ogg page headers. Read through, a 100 KB cover kept Opus
 * silent for 15 s */
#define OGG_SKIP_LARGE_COMMENTS
/* buffering.c: no new handle where a running read still writes, though the
 * codec has cut the file's tag off meanwhile */
#define BUFFERING_RESERVES_RUNNING_READ
/* playback.c: a song that finds no room because the cover kept from the songs
 * before it lies in the way is loaded to its end without that cover. It was
 * skipped (a WMA after an MP3 of the same folder; more rarely without a change
 * of codec), or if it was its cuesheet that found none, playback stood still */
#define KEPT_COVER_MAKES_ROOM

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
    X(PIN_KEY,         27, KEYS)        /* low: Vol+ held (the one GPIO key): L-F-0031, measured */ \
    X(PIN_PHONES,      63, KEYS)        /* low: a plug in the jack, high without (its pad's bits 11:8 clear): measured 2026-12-15 */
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
