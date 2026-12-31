/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The Tengsen players on the Actions Lark SoC (TS17, TS28): what they share.
 * Each player's config (config/ts17.h, config/ts28.h) sets its own model,
 * keys, panel, inputs, radio, Bluetooth, battery and build switches, then
 * includes this. Code: the SoC's in firmware/target/arm/lark/, the family's
 * in firmware/target/arm/tengsen/, each player's in tengsen/<player>/.
 *
 * NOT FROM A SCHEMATIC: wiring and values come from the Lark clean room's
 * facts (L-F-nnnn, read from stock) and from measurement on the players;
 * GUESS marks a value neither has settled, which may be wrong or
 * misleading. A fact for one player is not a fact for the other unless it
 * says so.
 */
#include "ourplayers.h"
#ifndef BOOTFILE_EXT
#error "a Tengsen player's config sets its own settings before tengsen.h"
#endif
#define BOOTFILE     "rockbox." BOOTFILE_EXT
#define BOOTDIR      "/.rockbox"

#define CONFIG_CPU LARK
#define CPU_FREQ   96000000     /* as the boot ROM leaves it */
/* Boosted: stock's top rate (system-lark.c) */
#define HAVE_ADJUSTABLE_CPU_FREQ
#define CPUFREQ_NORMAL  96000000
#define CPUFREQ_MAX    128000000
#define CPUFREQ_DEFAULT CPUFREQ_NORMAL

/* A colour panel on the SoC's LCD controller (lcd-tengsen.c); it sleeps a
 * while after the backlight goes off (setting "Sleep (after backlight off)") */
#define CONFIG_LCD      LCD_TENGSEN
#ifndef SIMULATOR
/* An LCD update yields until the panel has it: the scroll thread pushes its
 * line only after restoring the UI thread's viewport (lcd-scroll.c) */
#define HAVE_LCD_UPDATE_SLEEPS
#endif
#define HAVE_LCD_ENABLE
#define HAVE_LCD_SLEEP
#define HAVE_LCD_SLEEP_SETTING
#define LCD_DEPTH       16
#define LCD_PIXELFORMAT RGB565
#define HAVE_LCD_COLOR
#define HAVE_LCD_BITMAP

/* The backlight on a PWM pin (backlight-lark.c, PIN_BACKLIGHT) */
#define HAVE_BACKLIGHT
#define HAVE_BACKLIGHT_BRIGHTNESS
#define MIN_BRIGHTNESS_SETTING     1
#define MAX_BRIGHTNESS_SETTING     10
#define DEFAULT_BRIGHTNESS_SETTING 6

/* On-chip DAC (audiohw-lark.c, pcm-lark.c) */
#define HAVE_LARK_CODEC
#define HAVE_SW_VOLUME_CONTROL      /* for the Bluetooth sink; the DAC has its own */
#define HW_SAMPR_CAPS (SAMPR_CAP_48 | SAMPR_CAP_44)

/* RTC_0 stops at power-off; the PMU's 8 Hz counter carries the time across
 * (rtc-lark.c) and gives the wake-up alarm */
#define CONFIG_RTC RTC_LARK
#if !defined(BOOTLOADER) && !defined(SIMULATOR)
#define HAVE_RTC_ALARM
#define HAVE_RTC_STATE_FILE
#endif

#define CONFIG_STORAGE STORAGE_SD
#define HAVE_FLASH_STORAGE
#define HAVE_FAT16SUPPORT

#define CONFIG_BATTERY_MEASURE   VOLTAGE_MEASURE
/* A charger on the board charges from USB by itself; software can't stop
 * or limit it, so no Charge Limit (power-lark.c) */
#define CONFIG_CHARGING          CHARGING_MONITOR

/* USB: the SoC's device controller (usb-drv-lark.c), high speed, PIO. VBUS
 * is the DC5V input, so a charger and a host look the same until the host's
 * first request. USB_PRODUCT_ID is the player's. */
#define HAVE_USBSTACK
#define USB_RELEASE_BEFORE_MOUNT    /* sd-lark.c: a card that was out */
#define USB_HAS_BULK
#define USB_NUM_ENDPOINTS 5
#define USB_DEVBSS_ATTR __attribute__((aligned(32)))
#define USB_VENDOR_ID  0x1209   /* pid.codes test ID */
#define HAVE_USB_POWER          /* "USB mode": mass storage or charge only */
#define USB_DETECT_BY_REQUEST
#ifndef SIMULATOR
#define HAVE_USB_AFTER_PLUGIN   /* a plugin that holds the heap leaves first */
#endif

/* Bluetooth (ts17.h, ts28.h): the controller completes Write_Scan_Enable
 * as a link goes down, or as it starts, and can still drop the page scan;
 * the host stack writes it again this long after (firmware/bluetooth) */
#define BT_SCAN_REWRITE (HZ)

/* The on/off key held: power-off, also while charging */
#define HAVE_SW_POWEROFF
#define HAVE_POWEROFF_WHILE_CHARGING
/* and timed in the tick, so that a stuck UI can't stop it (button.c) */
#define HAVE_POWEROFF_HOLD_TIMED

#define HAVE_SEMAPHORE_OBJECTS
#define INCLUDE_TIMEOUT_API

/* Memory (firmware/target/arm/lark/app-lark.lds): the core runs from NOR; its
 * data, bss, the buffer heap and the codec and plugin buffers are in the
 * 4 MiB PSRAM; IRAM sections and stacks in SRAM. */
#define CODEC_SIZE         0x80000
#define PLUGIN_BUFFER_SIZE 0x80000
/* The MPEG player's libmpeg2 share (mpegplayer.h): its chunk buffer
 * (mpeg2dec_config.h, 64 KB) and three frames up to 352x288; the disk buffer
 * gets the rest. Here, not on CONFIG_CPU, so the simulator, whose heap is the
 * player's, runs out where the player does. */
#define LIBMPEG2_ALLOC_SIZE (576*1024)
/* The PCM ring: about a second, as upstream's players up to 2 MiB have, not
 * the three seconds (526 KB) MEMORYSIZE 4 gives. The heap holds ~1.26 MB:
 * a 240x320 theme's fonts and images (~815 KB) left less than the ring, and
 * the next play panicked (EOM in audio_reset_buffer_noalloc). */
#define TARGET_PCM_BUFFER_SIZE (22 * 8192)
/* MAD's largest decode frame is over 7 KiB, before its callers: the
 * default 9 KiB left ~1.3 KiB at a pcmbuf wait (the YP3 has 12 too). */
#define TARGET_CODEC_STACK_SIZE (12 * 1024)
/* The 11 files that MEMORYSIZE 4 gives are all in use with a song and a theme
 * of several fonts. An app keeps files open too (Covers two), and then no song
 * could start. Every open file and directory holds a buffer of the disk cache,
 * and the FAT code needs ~10 more at once. */
#define MAX_OPEN_FILES     16
#define MAX_OPEN_DIRS      12
#define DC_NUM_ENTRIES     (MAX_OPEN_FILES + MAX_OPEN_DIRS + 10)
#define DC_MAP_NUM_ENTRIES 128

#define HAVE_TAGCACHE
/* No dircache or RAM database to lend the commit a buffer: Initialize Now
 * and Update Now stop playback and commit from the free RAM (tagcache.h),
 * not at the next boot */
#define TAGCACHE_BUILD_NOW
#define HAVE_VIDEOPLAYER_MPG    /* MPEG files in the Video Player, without mpegplayer,
                                   which needs more memory than most themes leave */

/* Pads: every GPIO pad the family's drivers use, X(name, GPIO, owner),
 * the owner the one driver that may set it up (gpio-lark.h); each player
 * adds its own and makes the board's list (LARK_BOARD_PADS).
 * NOT FROM A DATASHEET: from the Lark clean room's facts (read from stock
 * on the TS17, the TS28's the same bytes) and measurement on the players;
 * entries tagged GUESS are unverified and may be wrong or misleading. */
#define TENGSEN_PADS(X) \
    X(PIN_PANEL_RESET,  5, LCD)         /* low pulse resets the panel: L-F-0028 */ \
    X(PIN_SD_BUS0,      8, SD)          /* SD command and data lines, which is */ \
    X(PIN_SD_BUS1,      9, SD)          /* which not known: L-F-0024 */ \
    X(PIN_SD_CLK,      10, SD)          /* GUESS the clock (its own pad value): L-F-0024 */ \
    X(PIN_SD_BUS2,     11, SD) \
    X(PIN_SD_BUS3,     12, SD) \
    X(PIN_SD_BUS4,     13, SD) \
    X(PIN_LCD_D0,      14, LCD)         /* panel bus, function 0x13: L-F-0028; */ \
    X(PIN_LCD_D1,      15, LCD)         /* GUESS 14..21 the data lines in order */ \
    X(PIN_LCD_D2,      16, LCD) \
    X(PIN_LCD_D3,      17, LCD) \
    X(PIN_LCD_D4,      18, LCD) \
    X(PIN_LCD_D5,      19, LCD) \
    X(PIN_LCD_D6,      20, LCD) \
    X(PIN_LCD_D7,      21, LCD) \
    X(PIN_I2C_0,       24, I2C)         /* I2C0's SCL and SDA, which is which */ \
    X(PIN_I2C_1,       25, I2C)         /* not known: L-F-0040 */ \
    X(PIN_LCD_CS,      30, LCD)         /* panel bus, its own pad value; GUESS chip select: L-F-0028 */ \
    X(PIN_LCD_CTL0,    32, LCD)         /* panel bus control lines, roles not */ \
    X(PIN_LCD_CTL1,    33, LCD)         /* known: L-F-0028 */ \
    X(PIN_LCD_CTL2,    34, LCD) \
    X(PIN_TE,          35, LCD)         /* the panel's TE, high from the vertical blank: L-F-0028, measured */ \
    X(PIN_BACKLIGHT,   55, BACKLIGHT)   /* PWM channel LARK_BACKLIGHT_PWM; low: off: L-F-0030 */ \
    X(PIN_SD_POWER,    56, SD)          /* high: card powered: L-F-0024 */ \
    X(PIN_SD_DETECT,   64, SD)          /* low: card present: L-F-0024, measured */
#define LARK_BACKLIGHT_PWM  6           /* L-F-0030 */

/* FM: an RDA5807 on the board's I2C bus (tuner-tengsen.c), its 24 MHz
 * reference from the SoC (CLK_MODE 101, L-F-0040; stations' RDS at their
 * labelled frequencies on both players), its audio through the ADC
 * (audio-tengsen.c). Which LNA input has the antenna is the player's
 * (RDA5802_SYSCONFIG2_INIT). */
#define CONFIG_TUNER RDA5802
#define RDA5802_POWERCFG_INIT   0xC451
#define HAVE_RDS_CAP
#define CONFIG_RDS (RDS_CFG_POLL | RDS_CFG_PROCESS)
#define CONFIG_RDS_POLL_TICKS 2
#define RDA5802_RDS
#ifndef SIMULATOR
#ifdef LARK_DEV
/* The RDS thread and the dev shell's six (apps/dev_shell.c: health, the
 * shell, usbstorage, unplug, monitor, keys): uncounted, they left a
 * plugin's third thread no slot (mpegplayer's buffering thread) */
#define TARGET_EXTRA_THREADS 7
#else
#define TARGET_EXTRA_THREADS 1  /* RDS thread */
#endif
#endif
/* The tuner's line gain (0.1 dB, lark_codec.h): at -6 dB a station peaks
 * around -9 dBFS on both players, at +12 dB it clips the ADC (measured on
 * the TS28 2026-11-19, on the TS17 2026-11-22) */
#define LARK_LINE_GAIN_DEFAULT (-60)

/* Album art without a cover in the playback buffer: decoded once into a file
 * on the card, beside the music, and drawn from it (recorder/albumart_cache.h).
 * In the buffer it came before its song, which started 10 s late with a 5 MB
 * cover. The buffer takes the whole heap, so the decoder has a block of its
 * own; the radio's station pictures go the same way. */
#define HAVE_ALBUMART_CACHE
#define ALBUMART_CACHE_OWN_MEMORY
#define HAVE_RADIO_COVERS

#ifndef BOOTLOADER
/* A key press nobody serves for 10 min stops the watchdog's feeds, as a
 * hang does (button_queue.c, system-lark.c); dev builds log it from 120 s */
#define HAVE_STUCK_UI_WATCH
#define HAVE_STUCK_UI_TRIP
#endif

/* Dev builds (LARK_DEV, set from the player's own build switch) */
#ifdef LARK_DEV
#define HAVE_DEVLOG                 /* devlog.h; the ring: dev-lark.c */
/* The CDC-ACM dev shell (apps/dev_shell.c) beside charge-only USB */
#define USB_ENABLE_SERIAL
#define USB_SERIAL_RX_HOOK dev_serial_rx
#define USB_SERIAL_RX_WHOLE_PACKET  /* usb-drv-lark.c drops a longer packet */
#endif
