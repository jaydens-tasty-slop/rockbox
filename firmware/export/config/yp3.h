/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The YP3, and with YP3_VARIANT_T28M (config/yp3t28m.h) the YP3-T28M:
 * this SoC and its drivers on a board with a 240x320 touch panel and three
 * keys, in its own build. */
#include "ourplayers.h"
#ifdef YP3_VARIANT_T28M
#define MODEL_NAME "YP3-T28M SL6801 (experimental)"
/* Bluetooth device name: the controller keeps only 32 bytes of it */
#define BT_LOCAL_NAME "Rockbox YP3-T28M"
#else
#define MODEL_NAME "YP3 SL6801 (experimental)"
/* Bluetooth device name: the controller keeps only 32 bytes of it */
#define BT_LOCAL_NAME "Rockbox YP3"
#endif
#define MODEL_NUMBER 255
/* what the player has; MEMORYSIZE, in whole megabytes, says 1 */
#define PLAYER_RAM_SIZE (512 * 1024)
#ifndef SIMULATOR
/* Filesystem handles and disk cache. Every open file and directory keeps
 * one disk-cache sector buffer while open; the FAT code needs ~10 more at
 * once. With too few left the LRU evicts sectors still in use and directory
 * writes go astray (seen as "Dir entry ... is not free" / duplicate entries
 * with 16 entries for 8 files + 6 dirs, and with 8 for 4 + 2). */
/* a theme's fonts up to 5 (and fallback.fnt), playback 2-4, and up to 4 while
 * the database loads a list of songs: with 10, that list stopped the music
 * under a theme with 4 such fonts. One more for the next song, whose file
 * stays open while its codec and cover load (TARGET_BUFFERING_KEEP_FD) */
#if defined(YP3_VARIANT_T28M)   /* not measured there */
#define MAX_OPEN_FILES      10
#elif defined(YP3_ACCESSIBLE)   /* and the voice file, open while it speaks */
#define MAX_OPEN_FILES      14
#else
#define MAX_OPEN_FILES      13
#endif
#define MAX_OPEN_DIRS       6   /* database scan holds one per folder level */
/* plugins/lib/mul_id3.c (stats, properties): the folder walk closes a
 * folder while it walks a subfolder, so depth is not capped at 6 (torture:
 * stats failed on /.rockbox/rocks/games/gamebuino/reuben/assets) */
#define PLUGIN_DIRWALK_REOPEN
#define DC_NUM_ENTRIES      (MAX_OPEN_FILES + MAX_OPEN_DIRS + 10)
#define DC_MAP_NUM_ENTRIES  96
/* Keep FAT sector aggregation within the YP3 adapter's 128-sector cap. */
#define FAT_MAX_TRANSFER_SIZE 128
#endif
#define CONFIG_CPU SL6801
#define CPU_FREQ 192000000
/* PLL2 384 MHz / 6 or / 2 (system-sl6801.c); 192 MHz is the highest verified. */
#define HAVE_ADJUSTABLE_CPU_FREQ
/* UI work after a key runs boosted (WPS entry starved audio) */
#define HAVE_GUI_BOOST
#define CPUFREQ_MAX     192000000
#define CPUFREQ_NORMAL   64000000
#define CPUFREQ_DEFAULT CPUFREQ_NORMAL
#ifndef SIMULATOR
#define TIMER_FREQ CPU_FREQ
#else
/* Explicit host heap, independent of the historical MiB feature bucket. */
#ifdef YP3_VARIANT_T28M
/* The YP3's less the device heap the T28M lacks (24 KiB), so both
 * simulators sit as far above their devices */
#define TARGET_SIMULATOR_HEAP_SIZE (176 * 1024)
#else
#define TARGET_SIMULATOR_HEAP_SIZE (200 * 1024)
#endif
#endif
#ifdef YP3_VARIANT_T28M
/* Power (the PMU key), Vol+ and Vol- (the key ladder) and the touchscreen,
 * with the TS28's keypad and keymap (button-target.h has which key sends
 * what) */
#define CONFIG_KEYPAD TS28_PAD
#define HAVE_TOUCHSCREEN
#define HAVE_BUTTON_DATA
#define TOUCHSCREEN_POINTS 1    /* the touch chip's reports hold one point */
/* No key is Cancel in CONTEXT_STD: Power stops a job (keymap-ts28.c) */
#define HAVE_CONTEXT_JOB
/* Between two reports (touch-yp3.c): a quick swipe from an edge is past its
 * zone by the first one (gesture_from_edge()) */
#define TOUCH_REPORT_TICKS (HZ / 50)
/* The keyboard's characters tapped directly, with OK, Del and Cancel
 * below */
#define HAVE_KBD_POINT_MODE
/* Power held: power-off (POWEROFF_BUTTON), also while charging */
#define HAVE_SW_POWEROFF
#define HAVE_POWEROFF_WHILE_CHARGING
/* and timed in the tick, so that a stuck UI can't stop it (button.c) */
#define HAVE_POWEROFF_HOLD_TIMED
/* Power as a phone's: a tap locks the keys with the screen out, the next
 * press unlocks and lights it (action.c); held, Home, then power-off. Its
 * key sends BUTTON_BACK (button-target.h, KEYLOCK_SCREEN_OFF_BUTTON) */
#define HAVE_KEYLOCK_SCREEN_OFF
/* The touch UI's enhancements. A build with TOUCH_VANILLA (EXTRA_DEFINES)
 * leaves them out, to show the difference: stock Rockbox's touch, keys and
 * themes. No release is built with it. No frame transitions
 * (HAVE_UI_TRANSITIONS): no RAM for their frames. */
#ifndef TOUCH_VANILLA
#define HAVE_TOUCH_GESTURES     /* the edges' swipes, the swipe back */
#define HAVE_TOUCH_FLING        /* lists track the finger and coast, the EQ's
                                 * sliders follow it (the touch driver times
                                 * its reports with lcd_usec()) */
/* skin engine extras: %xl(...,over), rounded popups, "accent color" */
#define HAVE_SKIN_FX
/* a moving list's rows move with the panel's own scroll (lcd_vscroll()):
 * a frame draws and sends only the rows that come in */
#define HAVE_LCD_VSCROLL
#if defined(YP3_DEV) || defined(SIMULATOR)
#define HAVE_PLUGIN_VSCROLL     /* the same for the apps' lists (lib/ui) */
#endif
/* the theme of a first boot and of a settings reset (settings.c):
 * .rockbox/themes/cabbiev3.cfg, cabbiev3 lite on this card (the vanilla
 * build keeps cabbiev2) */
#define DEFAULT_THEME "cabbiev3"
#endif
#else
#define CONFIG_KEYPAD YP3_PAD
/* The YP3-V's volume rocker works in lists too (the other boards have none) */
#define HAVE_VOLUME_IN_LIST
#endif
/* key_text(): the keymap's words for Home, for the first-boot welcome and
 * plugins' start screens (the one image names the YP3-S's own chord) */
#define HAVE_KEY_TEXT
#ifndef YP3_VARIANT_T28M
/* The first-boot welcome (apps/plugins/welcome.c), for players without a key
 * or a stroke that everyone takes for Home */
#define HAVE_WELCOME
#endif
/* the touch-first rewrites of stock plugins (apps/plugins/clockapp, ...)
 * replace the stock ones; they draw in colour */
#ifndef YP3_ACCESSIBLE
#define HAVE_MODERN_PLUGINS
#endif
#ifndef YP3_VARIANT_T28M
/* The PMU key's long press powers off (button-yp3.c): the centre key, or
 * the YP3-V's side Power key. Plugins get the centre as a plain key
 * (button_set_power_hold(); the V's Power keeps its hold), and the main
 * menu offers Shut down instead. */
#define HAVE_SELECT_POWER_KEY
#endif
/* system_reboot_recovery(): into ROM USB (recovery reason 7); also on the
 * host's USB request (usb_core.c). The player only: the simulator has no
 * ROM to return to. */
#ifndef SIMULATOR
#define HAVE_REBOOT_RECOVERY
#endif
#define CONFIG_LCD LCD_YP3
#ifdef YP3_VARIANT_T28M
#define LCD_WIDTH 240
#define LCD_HEIGHT 320
#define LCD_DPI 143     /* 2.8" diagonal */
/* A d-pad and keys drawn under games that need buttons; a finger on them
 * presses BUTTON_PAD_* (drivers/onscreen_pad.c). The panel reports one. */
#define HAVE_PAD_BUTTONS
#define HAVE_ONSCREEN_PAD
/* the tallest game canvas the pad's layout leaves */
#define ONSCREEN_PAD_CANVAS_H 205
#define SIMULATOR_TARGET_DPI    /* the simulator's too: its touch slop, edges and
                                 * list rows are the player's (config/sim.h) */
#else
#define LCD_WIDTH 128
#define LCD_HEIGHT 160
#define LCD_DPI 100
#endif
/* Three default WPS metadata lines, plus one spare scrolling line. */
#define LCD_SCROLLABLE_LINES 4
/* Yes/no prompts wrap at spaces instead of scrolling (gui/yesno.c) */
#define HAVE_YESNO_WORDWRAP
#ifndef YP3_VARIANT_T28M
/* On-screen keyboard: every character on one page of 16-cell rows, and a
 * hint line naming the hold actions that finish an edit (five keys, no
 * touch buttons; recorder/keyboard.c) */
#define HAVE_KBD_COMPACT_LAYOUT
#endif
#ifndef YP3_VARIANT_T28M
/* With Left or Right held too it is a chord of its own (Up+Left: Home),
 * which stays where it is in languages written from right to left */
#define RTL_CHORD_BUTTON BUTTON_UP
#endif
/* a phone's keyboard (recorder/keyboard_modern.c), the classic one by
 * choice; in colour, and it does not speak */
#ifndef YP3_ACCESSIBLE
#define HAVE_MODERN_KEYBOARD
#endif
/* plugins listed by name, with their own icons, and the ones opened last
 * (apps/plugin_list.h) */
#define HAVE_PLUGIN_INFO
#ifdef YP3_ACCESSIBLE
/* 2,560 B of framebuffer, not 40,960; the driver widens it as it sends */
#define LCD_DEPTH 1
#define LCD_PIXELFORMAT VERTICAL_PACKING
/* the picture's two colours (set pixels are bright), for screendumps and
 * the simulator */
#define LCD_DARKCOLOR       0x000000
#define LCD_BRIGHTCOLOR     0xffffff
#define LCD_BL_DARKCOLOR    0x000000
#define LCD_BL_BRIGHTCOLOR  0xffffff
#else
#define HAVE_LCD_COLOR
#define LCD_DEPTH 16                /* RGB565, the GC9106's native format */
#define LCD_PIXELFORMAT RGB565SWAPPED /* byte order the LCD FIFO sends (DMA) */
#ifdef YP3_VARIANT_T28M
/* The framebuffer holds palette colours (drivers/lcd-palette.c): 38,400 B
 * for 16, against 153,600 in RGB565. 4, 8 and 32 build too; at 32 (48,000 B)
 * a Vorbis or Opus track has no heap to spare with Bluetooth on. */
#define HAVE_LCD_PALETTE
#ifndef LCD_PALETTE_COLORS
#define LCD_PALETTE_COLORS 16
#endif
/* Album covers in RGB565 over their dithered copy in the framebuffer */
#if LCD_PALETTE_COLORS == 16 && defined(HAVE_LCD_VSCROLL)
#define HAVE_LCD_PHOTO
#endif
/* A full skin redraw lets the codec run between lines (skin_render.c) */
#define HAVE_SKIN_RENDER_YIELD
/* Now Playing redraws as its second changes, not five times a second: the
 * redraws took a fifth of the CPU, which HE-AAC over Bluetooth needs */
#define WPS_UPDATE_BY_SECOND
/* The fallback font's glyph cache (firmware/font.c), given back when anything
 * wants the memory: some 340 characters, a page of Chinese and its next */
#define FONT_FALLBACK_BIG_BUFSIZE 16000
#define FONT_FALLBACK_ROOM (6 * 1024)
#endif
#endif
#define HAVE_LCD_INVERT
#define HAVE_LCD_ENABLE
/* The panel sleeps a while after the backlight goes off (setting "Sleep
 * (after backlight off)"); waking it costs ~0.2 s, turning the light back
 * on within that time is instant. */
#define HAVE_LCD_SLEEP
#define HAVE_LCD_SLEEP_SETTING
#define HAVE_LCD_BITMAP
#define IRAM_LCDFRAMEBUFFER __attribute__((section(".framebuffer")))
#ifndef SIMULATOR
/* An LCD update sleeps (DMA and its mutex): the scroll thread pushes its
 * line only after restoring the UI thread's viewport (lcd-scroll.c) */
#define HAVE_LCD_UPDATE_SLEEPS
#endif
#define HAVE_YP3_CODEC
#define HAVE_SW_VOLUME_CONTROL
/* Software-volume chunks match the 256-sample mixer frame (saves 6 KiB). */
#define PCM_PLAY_DBL_BUF_SAMPLES 256
/* Amplifier on GPIO1.30 (the YP3-V's on GPIO1.6); no headphone detect. */
#define HAVE_SPEAKER
/* On: the headphone jack cuts the speaker in hardware (user test
 * 2026-10-20) */
#define DEFAULT_SPEAKER_MODE    1
#define HW_SAMPR_CAPS SAMPR_CAP_44
#ifndef SIMULATOR
/* USB: MUSB-style controller at 0x40040000 (usb-drv-yp3.c), full speed,
 * EP1 bulk IN/OUT, EP2 interrupt IN. */
#define HAVE_USBSTACK
#define USB_RELEASE_BEFORE_MOUNT    /* sd-yp3.c: a card that was out */
#define USB_HAS_BULK
#define USB_NUM_ENDPOINTS 3
#define USB_DEVBSS_ATTR __attribute__((aligned(4)))
#define USB_VENDOR_ID  0x1209   /* pid.codes test ID; not the ROM's 301a */
#define USB_PRODUCT_ID 0x0001
#define HAVE_USB_POWER          /* "USB mode": mass storage or charge only */
/* External power is the only cable signal (PC and wall charger look the
 * same): connect at once and enter USB mode on the first host request. */
#define USB_DETECT_BY_REQUEST
#if !defined(YP3_VARIANT_T28M) && !defined(BOOTLOADER)
/* A key press nobody serves for 10 min stops the watchdog's feeds, as a
 * hang does (button_queue.c, recovery-watchdog-yp3.c); dev builds log it
 * from 120 s. Not on the T28M, whose dev core has no room for it */
#define HAVE_STUCK_UI_WATCH
#define HAVE_STUCK_UI_TRIP
#endif
#ifdef YP3_DEV
#define HAVE_DEVLOG             /* devlog.h; the ring: dev-yp3.c */
/* CPU time per thread and in WFI for the dev shell's "load"
 * (kernel-sl6801.c; core_sleep() in system-target.h) */
#define HAVE_THREAD_CPU_ACCOUNTING
#define DEV_CARD_DIR "/yp3dev"  /* the dev shell's files on the card */
/* CDC-ACM dev shell (apps/dev_shell.c); shares EP1 with mass storage, so it
 * runs in charge-only mode while Rockbox keeps running. */
#define USB_ENABLE_SERIAL
#define USB_SERIAL_RX_HOOK dev_serial_rx
/* usb-drv-yp3.c: one request, one packet */
#define USB_SERIAL_RX_WHOLE_PACKET
#endif
/* Mass storage transfer buffers (default 2 x 64 KiB does not fit the
 * arena). */
#define USB_READ_BUFFER_SIZE  (16*1024)
#define USB_WRITE_BUFFER_SIZE (16*1024)
/* They are allocated when the host configures us, before playback is told
 * to stop for the disk; while playing, the audio buffer refuses to shrink
 * below its reserve and the allocation panicked with OOM (usb_storage.c) */
#define USB_STORAGE_ALLOC_HARD
#define HAVE_USB_AFTER_PLUGIN   /* a plugin that holds the heap leaves first */
#endif
#define CONFIG_RTC RTC_SL6801
/* RDA5807 (0x5808) on I2C (fmradio-i2c-yp3.c) */
#define CONFIG_TUNER RDA5802
/* Free the radio's and the recording screen's skins when a song, a plugin or the
 * database takes the heap: their parse tree, images and fonts would stay there.
 * A song takes the radio's station list too */
#define HAVE_SKIN_UNLOAD
/* 12 MHz reference (CLK_MODE 001): fmradio-i2c-yp3.c */
#define RDA5802_POWERCFG_INIT   0xC411
/* Antenna on LNAP (LNA_PORT_SEL 10, LNA_ICSEL 10), keeping Rockbox's seek threshold and full volume. */
#define RDA5802_SYSCONFIG2_INIT 0x86AF
/* RDS/RBDS: rda5802.c polls the tuner from its own
 * thread; rds.c adds programme type, call letters, RT+ artist/title and a
 * confirmed clock time (HAVE_RDS_EXTENDED). */
#define HAVE_RDS_CAP
#define CONFIG_RDS (RDS_CFG_POLL | RDS_CFG_PROCESS)
#define CONFIG_RDS_POLL_TICKS 2 /* RDSR is high ~42 ms of each 88 ms group */
#define RDA5802_RDS
#define HAVE_RDS_EXTENDED
#ifndef SIMULATOR
#ifdef YP3_VARIANT_T28M
#define TARGET_EXTRA_THREADS 2  /* RDS thread, touch thread (touch-yp3.c) */
#else
#define TARGET_EXTRA_THREADS 1  /* RDS thread */
#endif
#endif
#define INPUT_SRC_CAPS (SRC_CAP_MIC | SRC_CAP_FMRADIO)
#define HAVE_RECORDING          /* FM via the ADC capture (capture-yp3.c) */
#define REC_SAMPR_CAPS SAMPR_CAP_44
/* Pre-recording keeps encoded data in a ~60 KB buffer: ~3.7 s of MP3 at
 * 128 kbps, ~0.3 s of 44.1 kHz stereo WAV. Offering 30 s would promise
 * what the RAM cannot hold. */
#define REC_PRERECORD_MAX_SECONDS 5
#define REC_FREQ_DEFAULT REC_FREQ_44
#define REC_SAMPR_DEFAULT SAMPR_44
/* Recording in a heap of ~120 KiB at best: small PCM and stream buffers,
 * and recording refused (audio_recording_ready()) when a theme left too
 * little (recorder/pcm_record.c) */
#define PCMREC_LOWMEM
/* Bluetooth: the generic host stack (firmware/bluetooth/) on the on-chip
 * controller, target/arm/sl6801/yp3/bt-*-yp3.c. */
#define HAVE_BLUETOOTH
/* After each clock start the A2DP lead builds at an eighth of real time
 * (firmware/bluetooth/media.c): Opus speech and HE-AAC decode little faster
 * than that, and lost 0.1 s just after a song began */
#define BT_MEDIA_LEAD_RAMP 8
/* Long-lived pinned blocks (Bluetooth's) go to the heap's top, so they do
 * not split it when a short-lived block below is freed (core_alloc_top.h) */
#define HAVE_CORE_ALLOC_TOP
#ifndef SIMULATOR
/* The codec's audio PLL runs only while the built-in output is the sink
 * (or capture runs): pcm_sink_power() in pcm-yp3.c */
#define HAVE_PCM_SINK_POWER
#endif
/* A game controller or keyboard as buttons (firmware/bluetooth/hid.c), with
 * its own buttons (BUTTON_PAD_*) in the keymaps and plugins: undefine to
 * build without any of it. */
#ifndef YP3_VARIANT_T28M
/* Not on the T28M: its keypad (TS28_PAD with the touch grid) leaves no
 * room for the controller's buttons below BUTTON_REL (button.h), and has
 * no BUTTON_UP or BUTTON_DOWN for the d-pad. */
#define HAVE_BLUETOOTH_HID
#endif
#ifndef SIMULATOR
/* The RF calibration is reused from RAM or the card (bt_drv_cal_*) */
#define HAVE_BLUETOOTH_DRV_CAL
#endif
/* SBC: the portable encoder in IRAM (17% of a core at 192 MHz); the boot
 * ROM's float encoder (HAVE_BLUETOOTH_SBC_ENCODER, bt-sbc-yp3.c) needs no
 * SRAM but 53%, too much next to a codec. */
#define CONFIG_STORAGE STORAGE_SD
#define HAVE_FLASH_STORAGE
#define HAVE_FAT16SUPPORT
#define HAVE_SEMAPHORE_OBJECTS
#define INCLUDE_TIMEOUT_API
#ifdef YP3_DEV
#define YP3_DEV_LOG_BYTES 4096 /* dev-yp3.c log ring */
/* apps/dev_shell.c: the stacks of threads few runs start are not kept in RAM.
 * With them Vorbis, Opus and WMA had no room beside cabbiev2 */
#define DEV_STACKS_FROM_HEAP
#else
#define YP3_DEV_LOG_BYTES 0
#endif
#if defined(YP3_RECOVERY_WATCHDOG) && \
    (!defined(YP3_DEV) || defined(YP3_DEV_WATCHDOG_POWEROFF))
/* Release: a recovery watchdog reset (hang, fault, panic) ends powered
 * off instead of in ROM USB (recovery-watchdog-yp3.c). Dev builds keep the
 * ROM USB return unless YP3_DEV_WATCHDOG_POWEROFF (to test this path with
 * the dev config's return=/crash=). */
#define YP3_WATCHDOG_POWEROFF
#define YP3_RUN_MARKER_BYTES 8 /* recovery-watchdog-yp3.c run marker */
#else
#define YP3_RUN_MARKER_BYTES 0
#endif
/* Top of SRAM, kept across watchdog resets: fault record 128 + dev log +
 * run marker. */
#define YP3_DIAG_RETAINED_BYTES \
    (128 + YP3_DEV_LOG_BYTES + YP3_RUN_MARKER_BYTES)
/* The shared codec/plugin arena, below the retained records (sl6801.h). */
#define CODEC_SIZE (128 * 1024 - YP3_DIAG_RETAINED_BYTES)
#define PLUGIN_BUFFER_SIZE CODEC_SIZE
#define HAVE_SHARED_CODEC_PLUGIN_BUFFER
#define HAVE_MUSIC_AFTER_PLUGIN /* which stopped it (plugin_load()) */
/* Codecs too big for the arena run from flash (XIP): code and rodata in the
 * codec flash area, data, bss and hot code/tables (ICODE_ATTR...) in the
 * arena, the rest of the arena is their heap. The core
 * links below the area; the dev sdpush bundle starts at its end. */
#ifndef SIMULATOR   /* the simulator loads them whole */
#define HAVE_XIP_CODECS
#ifdef YP3_VARIANT_T28M     /* a larger core: touch, 240x320 */
#define XIP_CODEC_AREA_START 0x00cf0000 /* flash offset 0x0f0000 */
#else
#define XIP_CODEC_AREA_START 0x00ce0000 /* flash offset 0x0e0000 */
#endif
#define XIP_CODEC_AREA_SIZE  0x00070000 /* to flash offset 0x160000, 0x150000 */
#endif
/* HE-AAC: the SBR decoder (config.h enables it only with a 512 KiB codec
 * area) with its state trimmed to fit the arena plus the playback memory
 * lent while it plays (libfaad FAAD_SBR_LOWMEM). No PS:
 * HE-AAC v2 plays as mono. */
#define CODEC_AAC_SBR_DEC
#define FAAD_SBR_LOWMEM
/* one table for the long sine window and the MDCT: 4 KiB of the arena */
#define FAAD_SHARED_SINE_WINDOW
/* More codec memory trimmed for the arena, each explained where it is used:
 * Tremor's packed codebooks, small stream pages and one buffer for a large
 * page, not two; Opus's byte-wise CRC and one-page buffers; WMA's buffers on
 * the heap and its integer LSP curve; ffmpeg VLC setup with the caller's
 * scratch buffer. */
#define TREMOR_LOWMEM
#define TREMOR_ONE_PAGE
#define OPUS_LOWMEM
/* 60 ms at 270 kbps; the rest goes to the largest Ogg page: ffmpeg's of 1 s
 * are up to 28.5 KB at 192 kbps, and a larger one than fits is skipped */
#define OPUS_SMALL_PACKET 2048
#define WMA_HEAP_BUFFERS
#define WMA_NO_SOFT_FLOAT
#define FFMPEG_VLC_LOWMEM
/* MAD's largest decode frame is over 7 KiB, before its callers. */
#define TARGET_CODEC_STACK_SIZE (12 * 1024)
/* Measured peaks (dev `mem`, MP3/FM/recording): buffering 1.1 KiB (metadata
 * parsers reach ~3 KiB), audio 1.8 KiB, scroll ~0.1 KiB. */
#define TARGET_BUFFERING_STACK_SIZE (4 * 1024)
#define TARGET_AUDIO_STACK_SIZE (3 * 1024)
#define TARGET_SCROLL_STACK_SIZE (2 * 1024)
#define HAVE_XIP_CODEPAGE_TABLES
/* The UI language: one the flasher compiled into this NOR slot, read in
 * place (apps/language.c), else the built-in English. Between the dev
 * builds' file bundle and their run config (dev-yp3.h). */
#define HAVE_FLASH_LANGUAGE
#define FLASH_LANGUAGE_OFFSET 0x1e3000
#define FLASH_LANGUAGE_SIZE   0x10000
#define FLASH_LANGUAGE_ADDR   0x00de3000 /* XIP address of the offset */
/* a SETUP that comes while the USB thread hasn't done the bus reset yet is
 * answered after it, not dropped */
#define USB_KEEP_SETUP_OVER_RESET
/* Disk-only database with reduced buffers. */
#define HAVE_TAGCACHE
#define TAGCACHE_LOWMEM
/* An update's scan rules out new paths in RAM, not with a pass over the
 * filename tag file each (tagcache.c) */
#define TAGCACHE_SCAN_FILTER
/* main.c's boot hook runs the first-boot welcome plugin, which returns at
 * once when it has been shown for this release. Not in dev builds (their
 * runs inject keys from boot, and their card pushes land after the hook)
 * nor the simulator (scripted sim runs start their plugin through it), nor
 * the accessible build: it does not speak */
#if defined(HAVE_WELCOME) && !defined(YP3_DEV) && !defined(SIMULATOR) && \
    !defined(YP3_ACCESSIBLE)
#define AUTOROCK     PLUGIN_APPS_DIR "/welcome.rock"
#define AUTOROCK_ARG "boot"
#endif
/* Playback Settings > Diagnostic Log (apps/playback_diag.h) */
#define HAVE_PLAYBACK_DIAG
#ifdef YP3_ACCESSIBLE
/* Speech: apps/talk.c reads each clip from the card as it is spoken, 2 KiB at
 * a time, and keeps no clips and no index in RAM. The voice thread, which
 * reads them, needs the stack for it. */
#define TARGET_VOICE_STACK_EXTRA 0x7c0
#define DEFAULT_TALK_NAMES TALK_SPEAK_SPELL /* the file browser speaks too */
#else
#define HAVE_NO_VOICE /* no voice files: compile out talk/voice (frees RAM) */
#define SHORTCUTS_PER_HANDLE 1  /* 0.3 KB each, not 2.4 KB per four */
#endif
#define HAVE_NO_SOFTLOCK /* keymap has no key-lock action: hide its settings */
/* Cuesheet scratch is 73 KiB; exclude this option from the initial build. */
#define HAVE_MINIMAL_AUDIO_PROFILE
/* No pitch or speed control: the time-stretch stage and its buffers are
 * left out of the low-memory profile */
#define HAVE_NO_PITCHCONTROL
/* Backdrop images are not loaded (skins and the backdrop setting): each is
 * a whole 40 KiB frame of heap, and cabbiev2's two left playback without
 * its buffer (OOM panic). Skins keep their colours, fonts and icons. */
#define HAVE_NO_BACKDROP_FILES
/* No surround: its 31 KB delay buffer comes out of the playback buffer,
 * which then stayed shrunk (stutter until a reset) */
#define HAVE_NO_SURROUND
/* Album art without a cover in RAM: decoded once into a file on the card,
 * drawn from it (recorder/albumart_cache.h). Not on the accessible build's
 * 1-bit screen. */
#ifndef YP3_ACCESSIBLE
#define HAVE_ALBUMART
#define HAVE_ALBUMART_CACHE
/* Over Bluetooth the search and the decoder wait while the sound buffer is
 * low: beside AAC and high-rate FLAC the CPU has little to spare */
#define ALBUMART_CACHE_PACED
#define HAVE_JPEG
#define HAVE_BMP_SCALING
#endif
/* File lists in the small heap: names average 32 bytes here; 128 entries
 * were below an ordinary card's root ("Dir buffer is full" on every browse,
 * user 2026-10-21). */
#define AVERAGE_FILENAME_LENGTH     32
#define MAX_FILES_IN_DIR_DEFAULT    256
#define MAX_FILES_IN_DIR_MAX        512
#define MAX_FILES_IN_DIR_STEP       32
#define MAX_FILES_IN_PLAYLIST_MIN   100
#define MAX_FILES_IN_PLAYLIST_MAX   400
#define MAX_FILES_IN_PLAYLIST_STEP  100
/* The %pX tag's track lengths (skin_tokens.c) come from the heap once a theme
 * uses the tag */
#define PLPCT_ON_HEAP
/* metadata/ogg.c: find the last page backwards from the end; upstream reads
 * the last 64 kB a sector at a time, ~600 ms per Ogg track start */
#define OGG_METADATA_SCAN_BACK
/* libtremor/sharedbook.c: codebook setup in the arena (1.5 KB of the Vorbis
 * heap): from XIP flash it took ~1.7 s of every Vorbis start */
#define VORBIS_BOOK_INIT_ICODE
#define MAX_FONT_SIZE 4000
/* font.c refuses a font whose glyphs don't fit that limit */
#define HAVE_FONT_MIN_CACHE
/* font.c: a font's saved glyphs are read this many at a time (4 bytes of the
 * main thread's 6 KB stack each). 256 left 0.6 KB of it when a theme was
 * chosen in the menus. One glyph between two lots is not read ahead. */
#define TARGET_FONT_GLYPH_SORT 64
/* Decoded PCM ring in 4 KiB chunks: with 8 KiB chunks a 32 KiB ring
 * dropped whole mixer frames (the codec may only write when a chunk plus its
 * request is free). Measured stalls it must ride out:
 * settings writes up to ~540 ms, track starts ~185 ms, skin renders. */
/* Two PCM rings: while the codec leaves room
 * (MP3 from flash, FLAC, WAV, TTA, ALAC, WavPack...: up to ~65 KB) the
 * ring is in the codec arena's top (0.33 s) and costs no heap; codecs that
 * need the whole arena (AAC, Vorbis, Opus) get the smaller one (0.19 s) in
 * the playback block. */
#define TARGET_PCM_BUFFER_SIZE (32 * 1024)
#define TARGET_ARENA_PCM_SIZE (56 * 1024)
/* Vorbis, Opus, HE-AAC and WMA run from flash with their hot code in the
 * arena and need more heap than its rest: while they play, the playback
 * block lends them this much (apps/playback.c) */
#define HAVE_CODEC_EXTRA_BUFFER
#define TARGET_CODEC_EXTRA_SIZE (32 * 1024)
#ifdef YP3_VARIANT_T28M
/* Vorbis and Opus still start when a theme and Bluetooth leave 89 KB: with
 * the usual 8 KB of headroom, less than the full block (93 KB) was refused */
#define TARGET_AUDIO_BUFFER_HEADROOM (4 * 1024)
#endif
#define TARGET_PCMBUF_CHUNK_SIZE 4096u
/* Decode boosted whenever the ring is not full (the CPU idles in WFI once
 * it is): boosting at half a ring (~90 ms) came too late, TTA underran
 * every frame at 64 MHz. */
#define TARGET_PCMBUF_WATERMARK TARGET_ARENA_PCM_SIZE
/* A codec that finds the ring full re-checks every tick, not every 50 ms
 * (a quarter of the ring): UI work that doesn't yield, e.g. drawing Now
 * Playing (~100-120 ms), can start right after. Entering Now Playing
 * underran 7 times in 8 with 50 ms, 2 in 8 with one tick (2026-10-18). */
#define CODEC_PCMBUF_FULL_WAIT 1
/* The ring outlasts ~280 ms of CPU-bound work in another thread (threads
 * are not preempted): directory scans yield per entry. */
#define HAVE_FS_SCAN_YIELD
/* Rockbox Info: OK (Select or Right) only redraws with the free count that
 * FSInfo gives at mount and allocations keep current. The forced recount
 * reads the whole FAT under the disk writer lock (~35 s on a 32 GB card),
 * which freezes the UI and starves playback buffering. */
#define HAVE_NO_FREE_RECOUNT
/* Buffering allocation including its guard: 40 KiB of file data (~2.5 s at
 * 128 kbps); SD DMA refills it in milliseconds. The guard (default 32 KiB)
 * also caps codec requests: a 24-bit stereo FLAC/ALAC frame of 4096 samples
 * fits; larger requests used to wait forever. */
#define TARGET_AUDIO_BUFFER_CAP (64 * 1024)
/* playback.c: the played tracks' handles go at the change. A song behind one
 * that fits in the buffer whole is loaded before it, and stood still, silent,
 * when it needed their room */
#define PLAYED_TRACKS_FREED_AT_CHANGE
#define TARGET_GUARD_BUFSIZE (24 * 1024)
#ifndef YP3_VARIANT_T28M    /* not tried there */
/* Load the next track as soon as the last one is in (apps/playback.c), not
 * when its decoder ends: the load took 0.34 s for a FLAC with a cover and
 * 0.57 s in a library of 120 artists, with 0.25 s in the PCM buffer */
#define TARGET_AUDIO_BUFFER_CAP_LOAD_AHEAD
/* Open a track once, for the test, its metadata and its audio
 * (apps/buffering.c): each open searches the folders on the card again,
 * 60 ms in that library */
#define TARGET_BUFFERING_KEEP_FD
#endif
/* Smallest buffering size the playback buffer may shrink to when another
 * allocation needs heap (upstream 256 KiB, more than our whole buffer, so
 * it never shrank: USB storage's 32 KiB transfer buffer panicked with OOM
 * while playing with a theme loaded). Shrinking stops and resumes playback. */
#define TARGET_AUDIO_BUFFER_RESERVE (TARGET_GUARD_BUFSIZE + 8 * 1024)
/* font.c: characters the current font lacks come from /.rockbox/fallback.fnt
 * (buildzip.pl puts it there), in 4 KB of heap once a text needs one */
#define HAVE_FONT_FALLBACK
/* Glyph cache per skin font (%Fl without a count; upstream uses the UI
 * font's 250, ~12 KB for a 16 px font). Track titles rarely use more
 * distinct glyphs. Lavenia (four skin fonts) gained 4.5 KB of heap. */
#define TARGET_SKIN_FONT_GLYPHS 48
/* With glyph caches this small a glyph read from the card (which sleeps) is
 * common: text output from the UI and scroll threads takes a lock (font.h) */
#define HAVE_FONT_TEXT_LOCK
#define CONFIG_BATTERY_MEASURE VOLTAGE_MEASURE
/* The PMU charges by itself; power-yp3.c reports input/charging state. */
#define CONFIG_CHARGING CHARGING_MONITOR
/* Settings > System > Battery > Charge Limit (powermgmt.c, asked by
 * power-yp3.c) */
#define HAVE_CHARGE_LIMIT
/* On USB with charging off the battery rests: percent_to_volt_rest */
#define HAVE_BATTERY_REST_CURVE
/* PWM3 backlight (backlight-yp3.c): levels 1..10 = 10..100 % duty */
#define HAVE_BACKLIGHT
#define HAVE_BACKLIGHT_BRIGHTNESS
#define MIN_BRIGHTNESS_SETTING 1
#define MAX_BRIGHTNESS_SETTING 10
#define DEFAULT_BRIGHTNESS_SETTING 3
#define BATTERY_CAPACITY_DEFAULT 300
#define BATTERY_CAPACITY_MIN 300
#define BATTERY_CAPACITY_MAX 300
#define BATTERY_CAPACITY_INC 0
#define BOOTFILE_EXT "yp3"
#define BOOTFILE "rockbox." BOOTFILE_EXT
#define BOOTDIR "/.rockbox"
