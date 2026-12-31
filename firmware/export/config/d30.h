/* SPDX-License-Identifier: GPL-2.0-or-later */
/* D30: an SL6806 player, 240x296 colour touch panel (NV3030B on a
 * quad-SPI-style bus, Y4-F-0111), three keys, SD card. The SL6806 part is
 * sl6806.h, shared with the YP4 and M7; the board's tables are
 * yp4/board-d30.c. */
#define MODEL_NAME "D30 SL6806 (experimental)"
/* Bluetooth device name: the controller keeps only 32 bytes of it */
#define BT_LOCAL_NAME "Rockbox D30"
#define MODEL_NUMBER 249
/* Power (the PMU key), Vol+ and Vol- (Y4-F-0115) and the touchscreen, with
 * the TS28's keypad and keymap (yp3/button-target.h has which key sends
 * what) */
#define CONFIG_KEYPAD TS28_PAD
#define HAVE_TOUCHSCREEN
#define HAVE_BUTTON_DATA
#define TOUCHSCREEN_POINTS 1    /* one point per report (yp4/touch-d30.c) */
#ifndef BOOTLOADER
/* A touch that lands on a dark screen only lights it (firmware/drivers/
 * button.c), as on the enhanced touch builds: a tap in the dark answered Yes */
#define HAVE_WAKING_TOUCH
#endif
/* The touch UI's enhancements. A build with TOUCH_VANILLA (EXTRA_DEFINES)
 * leaves them out, to show the difference: no release is built with it */
#ifndef TOUCH_VANILLA
#define HAVE_TOUCH_GESTURES     /* the edges' swipes, the swipe back */
#define HAVE_TOUCH_FLING        /* lists track the finger and coast, the EQ's
                                 * sliders follow it (touch-d30.c times the
                                 * reports with lcd_usec()) */
#define TOUCH_REPORT_TICKS (HZ / 50)    /* touch-d30.c reads the point so often */
/* us (touchscreen.c): a finger at rest is reported too, so a gap is no pause:
 * the thread that reads was held up while a list was drawn */
#define TOUCH_TRACK_GAP 80000
/* reports (touchscreen.c): with fewer than this in a flick, three or four at
 * uneven times, the curve through them often said that it had stopped */
#define TOUCH_TRACK_SHORT 5
/* a tick (gesture.h): a quick flick from the lower or upper third of the list
 * went Home or was taken for the pull from the top */
#define TOUCH_REPORT_LATE 1
/* the swipe Home (transition.c), 1.4 in/s: strokes are short on a panel 1.4 in
 * high, and a finger that rests on it for 40 ms first is on its way too */
#define TOUCH_HOME_SPEED 14
/* a moving list's rows move with the panel's own scroll (lcd_vscroll()), over
 * a backdrop too where that is one colour behind them */
#define HAVE_LCD_VSCROLL
#define LCD_VSCROLL_PLAIN_BACKDROP
#define LCD_VSCROLL_PACED           /* lcd_vscroll() by 0 rows waits a refresh */
#define SB_WAITS_FOR_LIST            /* its draw costs the list a refresh */
#ifdef YP3_DEV
#define HAVE_LCD_VSCROLL_SWITCH     /* the dev shell's `vscroll 0`: drawn whole */
#define HAVE_PLUGIN_VSCROLL         /* the same for the apps' lists (lib/ui) */
#define LCD_VSCROLL_WAY 1           /* after a boot (lcd.h) */
#endif
/* skin engine extras: %xl(...,over), rounded popups, "accent color" */
#define HAVE_SKIN_FX
/* a new card's theme, in the release's bundle */
#define DEFAULT_THEME "cabbiev3"
#endif
/* The keyboard's characters tapped directly, with OK, Del and Cancel
 * below */
#define HAVE_KBD_POINT_MODE
#define MIN_GRID_SIZE 32    /* its row height, 4 mm: five rows a page fit */
#define HAVE_VOLUME_IN_LIST
/* Power as a phone's: a tap locks the keys and the touch with the screen out,
 * the next press unlocks and lights it (action.c); held, Home, then power-off.
 * Its key sends BUTTON_BACK (button-target.h, KEYLOCK_SCREEN_OFF_BUTTON) */
#define HAVE_KEYLOCK_SCREEN_OFF
/* so no key is Cancel in CONTEXT_STD: Power stops a job (keymap-ts28.c) */
#define HAVE_CONTEXT_JOB
/* key_text(): the keymap's words for Home */
#define HAVE_KEY_TEXT
/* Power held: power-off (POWEROFF_BUTTON), also while charging */
#define HAVE_SW_POWEROFF
#define HAVE_POWEROFF_WHILE_CHARGING
#define CONFIG_LCD LCD_YP3
#define LCD_WIDTH 240
#define LCD_HEIGHT 296
#define LCD_DPI 212     /* about 1.8" diagonal, judged by eye, not measured */
/* The letters an open font keeps: text for a finger's rows is 18 to 28 pixels
 * high, and 4000 bytes held 6 to 17 letters where a scrolling title has ~22,
 * each step reading the card */
#define MAX_FONT_SIZE 8000
#define SIMULATOR_TARGET_DPI    /* the simulator's too: its touch slop, edges
                                 * and list rows are the player's */
/* The panel's corners are rounded, as the YP4's: 58-66 pixels measured on
 * a grey screen (webcam), so one radius, the largest */
#define HAVE_LCD_ROUNDED_CORNERS
#define LCD_CORNER_RADIUS 66
/* Three default WPS metadata lines, plus one spare scrolling line. */
#define LCD_SCROLLABLE_LINES 4
/* Yes/no prompts wrap at spaces instead of scrolling (gui/yesno.c) */
#define HAVE_YESNO_WORDWRAP
/* FIRM at NOR 0x10000, its table at 0xf000 (Y4-F-0078; measured) */
#define SL6806_FIRM_OFFSET 0x10000
/* Charge current: PMU[0x16] = 0x93, 100 mA (Y4-F-0217); not the YP4's 150 or
 * the M7's 300 mA */
#define SL6806_CHARGE_CURRENT_REG 0x93
#define SL6806_CELL_MAH 500
#define BOOTFILE_EXT "d30"
/* Its boot loader is the YP4's, byte for byte (Y4-F-0079), so its stack is
 * too (Y4-F-0051); the early entry checks that */
#define SL6806_LOADER_STACK     0x83e470
#define SL6806_LOADER_STACK_TOP 0x83e870
/* Its own USB product id (pid.codes test IDs: the YP3 0001, TS17 0002,
 * TS28 0003, YP4 0004, M7 0005) */
#define USB_PRODUCT_ID 0x0006
#include "sl6806.h"
