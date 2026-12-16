/*
 * This config file is for Rockbox running natively on x86-64 PCs as a
 * UEFI application. Firmware boot services are kept alive and used as the
 * driver layer for display, keyboard and storage; audio is driven directly.
 */

/* For Rolo and boot loader */
#define MODEL_NAME      "UEFI PC"
#define MODEL_NUMBER    134

/* Rockbox files live here on the boot volume (also used by rb-loader.c) */
#define BOOTDIR "/.rockbox"

/* CPU defines */
#define CONFIG_CPU      X86_64_UEFI
/* Nominal only; the real clock is whatever the firmware left it at */
#define CPU_FREQ        1000000000

/* The whole image (code, data and every buffer) is placed in one block
 * of memory at a fixed address, see app.lds. */
#define UEFI_IMAGE_BASE 0x10000000

/* User timer: UEFI timer events count in 100ns units */
#define TIMER_FREQ      10000000

/* Kernel defines */
#define INCLUDE_TIMEOUT_API
#define HAVE_SEMAPHORE_OBJECTS

/* Buffer for plugins and codecs */
#define PLUGIN_BUFFER_SIZE  0x400000 /* 4 MiB */
#define CODEC_SIZE          0x200000 /* 2 MiB */

/* LCD defines: Rockbox renders at a fixed size which is scaled up by an
 * integer factor onto the firmware framebuffer. */
#define CONFIG_LCD          LCD_UEFI
#define LCD_WIDTH           320
#define LCD_HEIGHT          240
#define LCD_DEPTH           16
#define LCD_PIXELFORMAT     RGB565
#define LCD_DPI             96
#define HAVE_LCD_COLOR
#define HAVE_LCD_BITMAP
#define HAVE_LCD_ENABLE

/* No backlight; turning it off blanks the display */
#define HAVE_BACKLIGHT

/* Codec / audio hardware defines */
#define HW_SAMPR_CAPS       (SAMPR_CAP_48 | SAMPR_CAP_44)
#define HAVE_DUMMY_CODEC
#define HAVE_SW_TONE_CONTROLS
#define HAVE_SW_VOLUME_CONTROL

/* Keyboard keys are mapped onto the Gigabeat S keypad so the existing
 * keymaps and plugin button definitions can be reused unchanged. */
#define CONFIG_KEYPAD       GIGABEAT_S_PAD

/* Storage: the boot volume, accessed through EFI_BLOCK_IO_PROTOCOL */
#define CONFIG_STORAGE      STORAGE_RAMDISK
#define HAVE_FAT16SUPPORT

/* RTC: read through UEFI runtime services */
#define CONFIG_RTC          RTC_UEFI

/* Power management: a PC has no battery we can read */
#define HAVE_SW_POWEROFF

#define USB_NONE

/* Rockbox capabilities */
#define HAVE_FPU
#define HAVE_ALBUMART
#define HAVE_BMP_SCALING
#define HAVE_JPEG
#define HAVE_TAGCACHE
#define HAVE_QUICKSCREEN
#define HAVE_HOTKEY
#define HAVE_VOLUME_IN_LIST
#define AB_REPEAT_ENABLE
