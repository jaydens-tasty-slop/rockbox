/* SPDX-License-Identifier: GPL-2.0-or-later */
/* YP4: an SL6806 player (the SL6801's sibling), 240x296 colour panel, SD
 * card. The SL6806 part is sl6806.h, shared with the M7. */
#define MODEL_NAME "YP4 SL6806 (experimental)"
/* Bluetooth device name: the controller keeps only 32 bytes of it */
#define BT_LOCAL_NAME "Rockbox YP4"
#define MODEL_NUMBER 251
/* The YP3's five keys; the YP4 has two more.
 * TODO(yp4): its own keypad with the two extra keys. */
#define CONFIG_KEYPAD YP3_PAD
#define CONFIG_LCD LCD_YP3
#define LCD_WIDTH 240
#define LCD_HEIGHT 296
/* TODO(yp4): the panel's measured density; the YP3's for now */
#define LCD_DPI 100
/* The panel's corners are rounded: menus, the status bar, popups and the
 * keyboard keep clear of them (gui/viewport.c). The radius in pixels; the
 * four measured 58-63, each +-4, so one radius, the largest rounded up. */
#define HAVE_LCD_ROUNDED_CORNERS
#define LCD_CORNER_RADIUS 64
/* Three default WPS metadata lines, plus one spare scrolling line. */
#define LCD_SCROLLABLE_LINES 4
/* Yes/no prompts wrap at spaces instead of scrolling (gui/yesno.c) */
#define HAVE_YESNO_WORDWRAP
/* On-screen keyboard: every character on one page, and a hint line naming
 * the hold actions that finish an edit (no touch buttons;
 * recorder/keyboard.c) */
#define HAVE_KBD_COMPACT_LAYOUT
/* FIRM at NOR 0x10000, its table at 0xf000 (Y4-F-0078) */
#define SL6806_FIRM_OFFSET 0x10000
/* Charge current: PMU[0x16] = 0x9d, 150 mA (Y4-F-0127; power-yp4.c) */
#define SL6806_CHARGE_CURRENT_REG 0x9d
/* TODO(yp4): its cell's capacity is not known; the YP3's */
#define SL6806_CELL_MAH 300
#define BOOTFILE_EXT "yp4"
/* Its boot loader calls FIRM with MSP on its stack, 0x83e470 up to the top
 * 0x83e870 (Y4-F-0008, Y4-F-0051); the early entry checks that */
#define SL6806_LOADER_STACK     0x83e470
#define SL6806_LOADER_STACK_TOP 0x83e870
/* Its own USB product id (pid.codes test IDs: the YP3 0001, TS17 0002,
 * TS28 0003, M7 0005) */
#define USB_PRODUCT_ID 0x0004
#include "sl6806.h"
