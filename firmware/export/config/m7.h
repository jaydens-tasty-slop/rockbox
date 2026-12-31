/* SPDX-License-Identifier: GPL-2.0-or-later */
/* M7: an SL6806 player, 128x160 colour panel (ST7735S on an 8-bit bus,
 * Y4-F-0105), capacitive front keys, SD card. The SL6806 part is sl6806.h,
 * shared with the YP4; the board's tables are yp4/board-m7.c. */
#define MODEL_NAME "M7 SL6806 (experimental)"
/* Bluetooth device name: the controller keeps only 32 bytes of it */
#define BT_LOCAL_NAME "Rockbox M7"
#define MODEL_NUMBER 250
/* The YP3's five keys.
 * TODO(m7): its own keypad: the touch keys (Y4-F-0108), volume up and
 * down (Y4-F-0109) and the power key. */
#define CONFIG_KEYPAD YP3_PAD
#define CONFIG_LCD LCD_YP3
#define LCD_WIDTH 128
#define LCD_HEIGHT 160
/* TODO(m7): the panel's measured density; the YP3's for now */
#define LCD_DPI 100
/* Three default WPS metadata lines, plus one spare scrolling line. */
#define LCD_SCROLLABLE_LINES 4
/* Yes/no prompts wrap at spaces instead of scrolling (gui/yesno.c) */
#define HAVE_YESNO_WORDWRAP
/* On-screen keyboard: every character on one page, and a hint line naming
 * the hold actions that finish an edit (no touch buttons;
 * recorder/keyboard.c) */
#define HAVE_KBD_COMPACT_LAYOUT
/* The keypad light (pin 142; yp4/backlight-yp4.c), with Rockbox's button
 * light timeout */
#define HAVE_BUTTON_LIGHT
/* FIRM at NOR 0xc000, its table at 0xb000 (Y4-F-0078) */
#define SL6806_FIRM_OFFSET 0xc000
/* Charge current: PMU[0x16] = 0xbb, 300 mA (Y4-F-0127; power-yp4.c) */
#define SL6806_CHARGE_CURRENT_REG 0xbb
#define SL6806_CELL_MAH 260
#define BOOTFILE_EXT "m7"
/* Its boot loader, a different build from the YP4's, calls FIRM with MSP
 * on its own stack, 0x839e18 up to the top 0x83a218 (Y4-F-0181; measured
 * 0x83a208, Y4-F-0176); the early entry checks that */
#define SL6806_LOADER_STACK     0x839e18
#define SL6806_LOADER_STACK_TOP 0x83a218
/* Its own USB product id (pid.codes test IDs: the YP3 0001, TS17 0002,
 * TS28 0003, YP4 0004) */
#define USB_PRODUCT_ID 0x0005
#include "sl6806.h"
