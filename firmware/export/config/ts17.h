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
/* The first-boot welcome (apps/plugins/welcome.c): Home is no key of its own,
 * but a tap of the power key */
#define HAVE_WELCOME
/* font.c: characters the current font lacks come from /.rockbox/fallback.fnt
 * (buildzip.pl puts it there), in 16 KB of heap from the boot on */
#define HAVE_FONT_FALLBACK
#define FONT_FALLBACK_KEEP
/* its glyphs are read from the card, which sleeps: text output from the UI
 * and scroll threads takes a lock (font.h) */
#define HAVE_FONT_TEXT_LOCK
/* the touch-first rewrites of stock plugins (apps/plugins/clockapp, ...)
 * replace the stock ones */
#define HAVE_MODERN_PLUGINS
/* The YP3's keymap has no key-lock action: hide the lock settings */
#define HAVE_NO_SOFTLOCK
/* On-screen keyboard: the YP3's one-page layout for five keys (keyboard.c) */
#define HAVE_KBD_COMPACT_LAYOUT

#define LCD_WIDTH       128     /* ST7735-type panel */
#define LCD_HEIGHT      160
#define HAVE_MODERN_KEYBOARD    /* a phone's keyboard (keyboard_modern.c) */
#define LCD_DPI         100
#define IRAM_LCDFRAMEBUFFER __attribute__((section(".framebuffer"))) /* SRAM */
/* Yes/no prompts wrap at spaces rather than scroll (yesno.c) */
#define HAVE_YESNO_WORDWRAP
/* Settings' Invert: the panel inverts itself (lcd-tengsen.c) */
#define HAVE_LCD_INVERT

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
/* A theme with large fonts leaves less heap than the 2.2 MB of upstream's
 * buffers at this memory size: small PCM and stream buffers, the rest for
 * encoded data, and recording refused when that is too little
 * (recorder/pcm_record.c) */
#define PCMREC_LOWMEM

/* Fixes in shared code that the YP3's torture runs found (config/yp3.h has
 * each one's story). Threads are not preempted: directory scans, whole-FAT
 * counts and MP3 sync searches yield as they go. */
#define HAVE_FS_SCAN_YIELD
/* Rockbox Info's OK redraws with the free count kept since mount: a recount
 * reads the whole FAT (~35 s on a 32 GB card) and starves playback */
#define HAVE_NO_FREE_RECOUNT
/* metadata/ogg.c: the last page found backwards from the end, not by
 * reading the last 64 kB a sector at a time at every Ogg track start */
#define OGG_METADATA_SCAN_BACK
/* plugins/lib/mul_id3.c: the folder walk is not capped at 6 levels */
#define PLUGIN_DIRWALK_REOPEN
/* A codec that finds the ring full re-checks every tick, not every 50 ms,
 * so UI work that doesn't yield can start right after */
#define CODEC_PCMBUF_FULL_WAIT 1

/* FM (config/tengsen.h): the antenna is on LNAP (RSSI 24 there against
 * 1-2 on LNAN or none, 2026-11-05) */
#define RDA5802_SYSCONFIG2_INIT 0x868F
/* The radio screen's RDS extras: programme type, call letters, RadioText+
 * artist and title (rds.c, radio_skin.c) */
#define HAVE_RDS_EXTENDED

/* Bluetooth: the SoC's controller (bt-lark.c) under Rockbox's host stack.
 * Its patch is a file in stock's file store, its address a stock setting;
 * both stay in NOR beside our image (stockfs-lark.c), read through a
 * window onto LARK_WINDOW_NOR. */
#define HAVE_BLUETOOTH
#define BT_LOCAL_NAME "Rockbox TS17"
/* A game controller or keyboard as buttons (firmware/bluetooth/hid.c): the
 * pad's buttons (BUTTON_PAD_*) sit above the player's, and the YP3's keymap
 * and plugin layouts, which this player uses, already map them */
#define HAVE_BLUETOOTH_HID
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
/* USB Remote Control: a keyboard and mouse for the computer while it is open */
#define HAVE_USB_REMOTE

/* This player's pads, beside the family's (config/tengsen.h has the rules) */
#define TS17_PADS(X) \
    X(PIN_KEY,         27, KEYS)        /* low: Vol+ held (the one GPIO key): L-F-0031, measured */ \
    X(PIN_PHONES,      63, KEYS)        /* low: a plug in the jack, high without (its pad's bits 11:8 clear): measured 2026-12-15 */
#define LARK_BOARD_PADS(X) TENGSEN_PADS(X) TS17_PADS(X)

/* The Lark chip code's switches, from this player's build switches */
/* main.c's boot hook runs the first-boot welcome plugin, which returns at
 * once when it has been shown for this release; not in dev builds nor the
 * simulator (as the YP3's) */
#if defined(HAVE_WELCOME) && !defined(TS17_DEV) && !defined(SIMULATOR)
#define AUTOROCK     PLUGIN_APPS_DIR "/welcome.rock"
#define AUTOROCK_ARG "boot"
#endif

#ifdef TS17_DEV
#define LARK_DEV
#define DEV_CARD_DIR "/ts17test"    /* the dev shell's files on the card */
#endif
/* system_reboot_recovery(): into USB download mode, also on the host's USB
 * request (usb_core.c), so a flasher needs no key chord. The player only:
 * the simulator has no download mode. */
#ifndef SIMULATOR
#define HAVE_REBOOT_RECOVERY
#endif
#ifdef TS17_RECOVERY_WATCHDOG
#define LARK_RECOVERY_WATCHDOG
#ifndef TS17_DEV
/* A release build powers off when anything goes wrong: never download mode
 * unasked, never a reboot into the same fault (system-lark.c) */
#define LARK_FAILSAFE
#endif
#endif

/* plugins listed by name, with their own icons, and the ones opened last
 * (apps/plugin_list.h) */
#define HAVE_PLUGIN_INFO

#include "tengsen.h"
