/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The SL6806 players (YP4, M7, D30): everything but the board (yp4.h, m7.h,
 * d30.h: model, keys, panel geometry, FIRM offset, charge current, the boot
 * file's name), which includes this after its own defines; the board's
 * tables are in yp4/board-*.c.
 *
 * Not from a datasheet or a schematic (there are none): hardware values here
 * and in the board's file come from the facts named beside them (Y4-F-nnnn)
 * or from measurement on the players. */
#include "ourplayers.h"
#ifndef SIMULATOR
/* Filesystem handles and disk cache, as on the YP3 (same RAM layout): every
 * open file and directory keeps one disk-cache sector buffer while open;
 * the FAT code needs ~10 more at once. */
/* a theme's fonts up to 8 and fallback.fnt, the voice file, a playlist and
 * its control file, the song and the next one, a cover, a search in the
 * database 3 */
#define MAX_OPEN_FILES      18
#define MAX_OPEN_DIRS       6
#define PLUGIN_DIRWALK_REOPEN
#define DC_NUM_ENTRIES      34
#define DC_MAP_NUM_ENTRIES  96
#if DC_NUM_ENTRIES < MAX_OPEN_FILES + MAX_OPEN_DIRS + 10
#error "disk cache too small for the open file/dir limits"
#endif
#define FAT_MAX_TRANSFER_SIZE 128
#endif
/* The SL6801 family; the chip switch selects the SL6806's blocks
 * (sl6801.h) */
#define CONFIG_CPU SL6801
#define SL6801_CHIP 6806
/* The boot loader leaves the CPU at 192 MHz; it stays there.
 * TODO(yp4): HAVE_ADJUSTABLE_CPU_FREQ once the SL6806's CPU divider and
 * core voltage are known. */
#define CPU_FREQ 192000000
#ifndef SIMULATOR
#define TIMER_FREQ CPU_FREQ
#else
/* A little under the YP4's heap (423,656 B in a dev build; the M7's is
 * larger), so the playback block a lending codec takes fits as there. */
#define TARGET_SIMULATOR_HEAP_SIZE (412 * 1024)
#endif
#define HAVE_LCD_COLOR
#define LCD_DEPTH 16
/* Plain RGB565: DMA frames go out high byte first (Y4-F-0148, measured
 * 2026-12-16); PIO pixels low byte first, so they are swapped
 * (Y4-F-0095) */
#define LCD_PIXELFORMAT RGB565
#define HAVE_LCD_ENABLE
#define HAVE_LCD_SLEEP
#define HAVE_LCD_SLEEP_SETTING
#define HAVE_LCD_BITMAP
/* In the upper half of the SRAM (app.lds) */
#define IRAM_LCDFRAMEBUFFER __attribute__((section(".framebuffer")))
/* The audio block's PCM sink (yp4/pcm-yp4.c), its level field the volume
 * (yp4/audiohw-yp4.c) */
#define HAVE_SL6806_CODEC
#define HW_SAMPR_CAPS SAMPR_CAP_44
/* FM: an RDA5807 kind (Y4-F-0229; yp4/fmradio-i2c-yp4.c) told of its 12 MHz
 * reference, without the direct input mode of Y4-F-0230's tables (bit 10):
 * with it the YP4's never completed a tune (measured 2026-12-24). The antenna
 * is on LNAP as in those tables and on the YP3; its supply is off while the
 * radio is */
#define CONFIG_TUNER RDA5802
#define RDA5802_SUPPLY_SWITCHED
#define RDA5802_POWERCFG_INIT   0xC011
#define RDA5802_SYSCONFIG2_INIT 0x86AF
/* The level still climbs for 400 ms after a tune (14 to 27 on a strong station,
 * YP4 2026-12-24), FM_TRUE is right at once: let that decide a scan */
#define RDA5802_SEEK_THRESHOLD  6
#define HAVE_RDS_CAP
#define CONFIG_RDS (RDS_CFG_POLL | RDS_CFG_PROCESS)
#define CONFIG_RDS_POLL_TICKS 2 /* RDSR is high ~42 ms of each 88 ms group */
#define RDA5802_RDS
#define HAVE_RDS_EXTENDED
#ifndef SIMULATOR
#ifdef HAVE_TOUCHSCREEN
#define RADIO_TOUCH_THREADS 2   /* RDS thread, touch thread (yp4/touch-d30.c) */
#else
#define RADIO_TOUCH_THREADS 1   /* RDS thread */
#endif
#ifdef YP3_DEV                  /* its three (dev_shell.c, dev-yp3.c), so that as
                                 * many are left for plugins as in a release */
#define TARGET_EXTRA_THREADS (RADIO_TOUCH_THREADS + 3)
#else
#define TARGET_EXTRA_THREADS RADIO_TOUCH_THREADS
#endif
#endif
/* The tuner's sound comes through the codec's inputs (yp3/capture-yp3.c).
 * TODO(yp4): the microphone's path is written, not tried */
#ifdef SL6806_MIC
#define INPUT_SRC_CAPS (SRC_CAP_MIC | SRC_CAP_FMRADIO)
#else
#define INPUT_SRC_CAPS SRC_CAP_FMRADIO
#endif
#ifdef SL6806_RECORDING         /* off: its RAM and flash (measured 2026-12-24) */
#define HAVE_RECORDING
#define REC_SAMPR_CAPS SAMPR_CAP_44
#define REC_FREQ_DEFAULT REC_FREQ_44
#define REC_SAMPR_DEFAULT SAMPR_44
#define PCMREC_LOWMEM
#endif
/* USB: the SL6801's MUSB-style controller (usb-drv-yp3.c), full speed;
 * the board part is usb-board-yp3.c (SL6801_CHIP 6806 branch). The cable is
 * read from the PMU (power-yp4.c); dev builds also need the run config's
 * usb=. */
#if !defined(SIMULATOR)
/* a phone's keyboard (recorder/keyboard_modern.c), the classic one by choice */
#define HAVE_MODERN_KEYBOARD
/* plugins listed by name, with their own icons, and the ones opened last
 * (apps/plugin_list.h) */
#define HAVE_PLUGIN_INFO
#define HAVE_USBSTACK
#define USB_RELEASE_BEFORE_MOUNT    /* sd-yp3.c: a card that was out */
#define USB_HAS_BULK
#define USB_NUM_ENDPOINTS 3
#define USB_DEVBSS_ATTR __attribute__((aligned(4)))
#define USB_VENDOR_ID  0x1209   /* pid.codes; USB_PRODUCT_ID per player */
#ifndef USB_PRODUCT_ID
#error "each SL6806 player config sets its own USB_PRODUCT_ID"
#endif
#define HAVE_USB_POWER
#define USB_DETECT_BY_REQUEST
/* a SETUP that comes while the USB thread hasn't done the bus reset yet is
 * answered after it, not dropped: the PC asks again only after 5 s */
#define USB_KEEP_SETUP_OVER_RESET
#ifdef YP3_DEV
/* CDC-ACM dev shell (apps/dev_shell.c); shares EP1 with mass storage */
#define USB_ENABLE_SERIAL
#define USB_SERIAL_RX_HOOK dev_serial_rx
#define USB_SERIAL_RX_WHOLE_PACKET
#endif
#define USB_READ_BUFFER_SIZE  (16*1024)
#define USB_WRITE_BUFFER_SIZE (16*1024)
/* A write that fails half way still ends in step with the host: the driver
 * has usb_drv_drop_out(). */
#define USB_STORAGE_FAILED_WRITE_IN_STEP
#define USB_STORAGE_ALLOC_HARD
#define HAVE_USB_AFTER_PLUGIN   /* a plugin that holds the heap leaves first */
#endif
#ifdef YP3_DEV
/* The dev build's log ring (devlog.h; dev-yp3.c, shared with the YP3: the
 * shared dev code keys on YP3_DEV).
 */
#define HAVE_DEVLOG
/* A key press nobody serves is logged (button_queue.c, log-only) */
#define HAVE_STUCK_UI_WATCH
/* The dev run config ("key=value" text, dev-yp3.h): NOR offset of the 4 KiB
 * sector past the image (app.lds asserts it), below the codec flash area. */
#define YP3_DEV_CONFIG_OFFSET (XIP_CODEC_AREA_START - SL6801_XIP_BASE - 0x1000)
/* The watchdog return when the run config gives none (or cannot be read):
 * no dev build stays up longer without "return=0" (dev-yp3.c). */
#define YP3_DEV_RETURN_SECONDS 300
/* CPU time per thread and in WFI for the dev shell's "load"
 * (kernel-sl6801.c; core_sleep() in system-target.h) */
#define HAVE_THREAD_CPU_ACCOUNTING
/* dev run config "silence=N": back to download mode N s after the last
 * shell command (recovery-watchdog-yp3.c) */
#define DEV_SHELL_SILENCE
#define DEV_CARD_DIR "/yp4dev"  /* the dev shell's files on the card */
#endif
#define CONFIG_STORAGE STORAGE_SD
/* The calendar in the chip's always-on block: the SL6801's words at the
 * SL6806's PMU_BASE (firmware/target/arm/sl6801/yp3/rtc-yp3.c) */
#define CONFIG_RTC RTC_SL6801
#define HAVE_FLASH_STORAGE
#define HAVE_FAT16SUPPORT
#define HAVE_SEMAPHORE_OBJECTS
#define INCLUDE_TIMEOUT_API
/* The entry (crt0.S) is the YP3's; with YP3_RECOVERY_WATCHDOG it sets the
 * SL6806's boot reason 7 and starts its watchdog through the ROM
 * (yp4/recovery-flags-yp4.c), so a hang, fault or panic returns the player
 * to the boot loader's download mode. */
/* system_reboot_recovery(): into the download mode, also on the host's USB
 * request (usb_core.c). The player only: the simulator has none. */
#ifndef SIMULATOR
#define HAVE_REBOOT_RECOVERY
/* A build on another SL6806 player, by the installer's flag, starts USB and
 * nothing else (yp4/model-yp4.c) */
#define HAVE_USB_ONLY_START
#endif
#ifdef YP3_DEV
#define YP3_DEV_LOG_BYTES 4096 /* dev-yp3.c log ring */
#else
#define YP3_DEV_LOG_BYTES 0
#endif
#if defined(YP4_REAL_POWEROFF) && !defined(YP3_DEV)
/* As in yp3.h: a release build doesn't arm the way into download mode; the
 * start after a watchdog reset powers off (power-yp4.c) */
#define YP3_WATCHDOG_POWEROFF
#define YP3_RUN_MARKER_BYTES 16 /* the switch-offs that failed with it */
#else
#define YP3_RUN_MARKER_BYTES 0
#endif
/* Top of SRAM, kept across watchdog resets: fault record 128 + dev log +
 * run marker (Y4-F-0051: neither the ROM nor the boot loader writes there). */
#define YP3_DIAG_RETAINED_BYTES \
    (128 + YP3_DEV_LOG_BYTES + YP3_RUN_MARKER_BYTES)
/* The YP3's 128 KiB codec arena under them, a plugin arena of its own
 * under that, so plugins run while music plays; then the framebuffer (4 KiB
 * pages); the core heap below runs up to the framebuffer, as one block
 * across both 512 KiB halves. */
#define SL6806_MODULE_BASE (0x00900000 - 128 * 1024)
#define CODEC_SIZE (128 * 1024 - YP3_DIAG_RETAINED_BYTES)
#define PLUGIN_BUFFER_SIZE (128 * 1024)
#define SL6806_PLUGIN_BASE (SL6806_MODULE_BASE - PLUGIN_BUFFER_SIZE)
#define SL6806_FB_BYTES ((LCD_WIDTH * LCD_HEIGHT * 2 + 0xfff) & ~0xfff)
#define SL6806_FB_BASE (SL6806_PLUGIN_BASE - SL6806_FB_BYTES)
/* Codecs in the codec flash area run from flash (XIP, uncached as on the
 * YP3): code and rodata there; data, bss and hot code/tables in the arena,
 * the rest of the arena their heap. The area holds only codecs that do not
 * play loaded whole from the card into the arena, as RAM runs them several
 * times faster (12/16: Vorbis 3.6x, AAC 2x). XIP maps all 4 MiB
 * (Y4-F-0142); the area is the MiB past the dev run config, and the core
 * links below it. Moving it is this one address: all of it stays below the
 * language slot. The card keeps every codec. */
#ifndef SIMULATOR   /* the simulator loads them whole */
#define HAVE_XIP_CODECS
#define XIP_CODECS_ALSO_ON_CARD
#define XIP_CODEC_AREA_START 0x00d40000 /* flash offset 0x140000 */
#define XIP_CODEC_AREA_SIZE  0x00100000 /* to flash offset 0x240000 */
#ifdef YP3_DEV
/* TODO(cleanup): the dev run config's "xipcodecs=off" loads every codec
 * from the card instead (apps/codecs.c), to measure one both ways */
#define XIP_CODECS_DEV_SWITCH
#endif
#endif
/* Codec memory trimmed for the arena, as on the YP3: Tremor's packed
 * codebooks and small stream pages; Opus's byte-wise CRC and one-page
 * buffers; WMA's buffers on the heap and its integer LSP curve; ffmpeg VLC
 * setup with the caller's scratch buffer. */
/* HE-AAC: the SBR decoder with its state trimmed (libfaad FAAD_SBR_LOWMEM),
 * as on the YP3; no PS: HE-AAC v2 plays as mono. */
#define CODEC_AAC_SBR_DEC
#define FAAD_SBR_LOWMEM
#define TREMOR_LOWMEM
#define OPUS_LOWMEM
#define WMA_HEAP_BUFFERS
#define WMA_NO_SOFT_FLOAT
#define FFMPEG_VLC_LOWMEM
/* MAD's largest decode frame is over 7 KiB, before its callers. The
 * simulator keeps its own stacks: a host signal frame overflows 2 KiB at
 * its first thread switch. */
#ifndef SIMULATOR
#define TARGET_CODEC_STACK_SIZE (12 * 1024)
#define TARGET_BUFFERING_STACK_SIZE (4 * 1024)
#define TARGET_AUDIO_STACK_SIZE (3 * 1024)
#define TARGET_SCROLL_STACK_SIZE (2 * 1024)
#endif
#define HAVE_XIP_CODEPAGE_TABLES
/* The UI language: one the flasher compiled into this NOR slot, read in
 * place (apps/language.c), else the built-in English. Clear of the ROM's
 * staging sector (0x3fb000) and PSMP (0x3fc000). */
#define HAVE_FLASH_LANGUAGE
#define FLASH_LANGUAGE_OFFSET 0x3e0000
#define FLASH_LANGUAGE_SIZE   0x10000
#define FLASH_LANGUAGE_ADDR   0x00fe0000 /* XIP address of the offset */
/* Disk-only database with reduced buffers. */
#define HAVE_TAGCACHE
#define TAGCACHE_LOWMEM
/* Speech: apps/talk.c reads each clip from the card as it is spoken, 2 KiB at
 * a time, and keeps no clips and no index in RAM. The voice thread, which
 * reads them, needs the stack for it. The voice file has the words of the
 * plugins too (english.lang). */
#define HAVE_SPOKEN_WORDS
#define TARGET_VOICE_STACK_EXTRA 0x7c0
#define HAVE_NO_SOFTLOCK /* keymap has no key-lock action: hide its settings */
/* Cuesheet scratch is 73 KiB; exclude this option from the initial build. */
#define HAVE_MINIMAL_AUDIO_PROFILE
/* No pitch or speed control: the time-stretch stage and its buffers are
 * left out of the low-memory profile */
#define HAVE_NO_PITCHCONTROL
/* Backdrop images load (skins and the backdrop setting; the YP4's 240x296
 * one is 139 KiB of heap) and give their memory back to an allocation that
 * cannot fit beside them: the playback block of a codec that borrows a
 * block (apps/playback.c). They load again once the heap has room. */
#define HAVE_BACKDROP_YIELD
/* A full skin redraw lets the codec run between lines (skin_render.c), as the
 * page of keys does (HAVE_KBD_DRAW_YIELD): typing left gaps in the music */
#define HAVE_SKIN_RENDER_YIELD
/* Album art without a cover in RAM: decoded once into a file on the card,
 * drawn from it (recorder/albumart_cache.h) */
#define HAVE_ALBUMART
#define HAVE_ALBUMART_CACHE
#define HAVE_BMP_SCALING
#define HAVE_JPEG
/* No surround: its 31 KB delay buffer comes out of the playback buffer */
#define HAVE_NO_SURROUND
/* File lists in the small heap */
#define AVERAGE_FILENAME_LENGTH     32
#define MAX_FILES_IN_DIR_DEFAULT    256
#define MAX_FILES_IN_DIR_MAX        512
#define MAX_FILES_IN_DIR_STEP       32
#define MAX_FILES_IN_PLAYLIST_MIN   100
#define MAX_FILES_IN_PLAYLIST_MAX   400
#define MAX_FILES_IN_PLAYLIST_STEP  100
#define OGG_METADATA_SCAN_BACK
#define VORBIS_BOOK_INIT_ICODE
/* Playback Settings > Diagnostic Log (apps/playback_diag.h) */
#define HAVE_PLAYBACK_DIAG
#ifndef SIMULATOR
/* An LCD update sleeps (its mutex and the frame's DMA): the scroll thread
 * pushes its line only after restoring the UI thread's viewport
 * (lcd-scroll.c), or that thread's text lands in the wrong one */
#define HAVE_LCD_UPDATE_SLEEPS
#endif
#if CONFIG_KEYPAD == YP3_PAD
/* As in yp3.h: Up+Left stays Home in languages written from right to left */
#define RTL_CHORD_BUTTON BUTTON_UP
/* The two keys beside the YP3's five are a game controller's A and B in
 * games (button_set_game_keys()) */
#define HAVE_PAD_BUTTONS
#ifndef SIMULATOR
#define HAVE_GAME_KEYS
#endif
#endif
#if CONFIG_KEYPAD == YP3_PAD && !defined(SIMULATOR)
/* The centre key held 3 s powers off, except in plugins, and the main menu
 * offers Shut down, as on the YP3 */
#define HAVE_SELECT_POWER_KEY
#ifndef YP4_REAL_POWEROFF
/* TODO(cleanup): until a hands test proves power-off and the wake
 * (power-yp4.c), both only say so */
#define TARGET_POWEROFF_UNPROVEN
#endif
#endif
/* The rewrites of stock plugins (apps/plugins/clockapp, ...) replace the
 * stock ones */
#define HAVE_MODERN_PLUGINS
/* Themes may use %Bt and %Bb in builds without Bluetooth: off, unknown */
#define HAVE_BLUETOOTH_TAGS
#ifndef MAX_FONT_SIZE
#define MAX_FONT_SIZE 4000
#endif
/* font.c refuses a font whose glyphs don't fit that limit */
#define HAVE_FONT_MIN_CACHE
/* PCM rings: 64 KiB (~370 ms) in the playback block, where the YP3's
 * 32 KiB ran dry at gapless track changes of AAC and Opus; 56 KiB in the
 * codec arena's top while the codec leaves room, as on the YP3. */
#define TARGET_PCM_BUFFER_SIZE (64 * 1024)
#define TARGET_ARENA_PCM_SIZE (56 * 1024)
/* Codecs that need more heap than the arena's rest borrow this much of the
 * playback block while they play (apps/playback.c): enough for Ogg's
 * largest page twice (Tremor holds a page in its
 * sync buffer and its stream body), so 1 s pages (ffmpeg's) play at any
 * bitrate; the file data beside it as in the other carving. */
#define HAVE_CODEC_EXTRA_BUFFER
#define TARGET_CODEC_EXTRA_SIZE (136 * 1024)
/* WMA takes 103,240 B of it whatever the bitrate (its tables, no pages):
 * a smaller block leaves the heap room beside it */
#define TARGET_CODEC_EXTRA_SIZE_WMA (104 * 1024)
#define TARGET_LEND_FILE_DATA (40 * 1024)
/* Load the next track as soon as the last one is in (apps/playback.c): with
 * the capped buffer it was loaded at the track change, and a Vorbis start
 * (its codebooks) outlasted the PCM ring */
#define TARGET_AUDIO_BUFFER_CAP_LOAD_AHEAD
#define TARGET_PCMBUF_CHUNK_SIZE 4096u
#define TARGET_PCMBUF_WATERMARK TARGET_ARENA_PCM_SIZE
#define CODEC_PCMBUF_FULL_WAIT 1
#define HAVE_FS_SCAN_YIELD
#define HAVE_NO_FREE_RECOUNT
#define TARGET_AUDIO_BUFFER_CAP (64 * 1024)
#define TARGET_GUARD_BUFSIZE (24 * 1024)
#define TARGET_AUDIO_BUFFER_RESERVE (TARGET_GUARD_BUFSIZE + 8 * 1024)
/* font.c: characters the current font lacks come from /.rockbox/fallback.fnt
 * (buildzip.pl puts it there), in 4 KB of heap once a text needs one */
#define HAVE_FONT_FALLBACK
#define TARGET_SKIN_FONT_GLYPHS 48
#define HAVE_FONT_TEXT_LOCK
/* The battery voltage and the charger through the PMU (power-yp4.c).
 * The capacity is the board's. */
#define CONFIG_BATTERY_MEASURE VOLTAGE_MEASURE
#define CONFIG_CHARGING CHARGING_MONITOR
#define BATTERY_CAPACITY_DEFAULT SL6806_CELL_MAH
#define BATTERY_CAPACITY_MIN SL6806_CELL_MAH
#define BATTERY_CAPACITY_MAX SL6806_CELL_MAH
#define BATTERY_CAPACITY_INC 0
/* Backlight on PWM channel 0.
 * TODO(yp4): backlight-yp4.c drives it; levels as the YP3's for now. */
#define HAVE_BACKLIGHT
#define HAVE_BACKLIGHT_BRIGHTNESS
#define MIN_BRIGHTNESS_SETTING 1
#define MAX_BRIGHTNESS_SETTING 10
#define DEFAULT_BRIGHTNESS_SETTING 6   /* 60%, Y4-F-0094 */
#define BOOTFILE "rockbox." BOOTFILE_EXT
#define BOOTDIR "/.rockbox"
/* Bluetooth: the YP3's driver (target/arm/sl6801/yp3/bt-*-yp3.c) on the SL6806
 * ROM's controller, with what yp3.h enables for it */
#define HAVE_BLUETOOTH
#define HAVE_CORE_ALLOC_TOP
#define HAVE_BLUETOOTH_HID
#ifndef SIMULATOR
#define HAVE_BLUETOOTH_DRV_CAL
#endif
