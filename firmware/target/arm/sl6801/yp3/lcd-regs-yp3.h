/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The panel controller's registers that both chips' drivers use, from
 * LCDC_BASE (sl6801.h). What only one chip's driver uses is in it (lcd-yp3.c,
 * yp4/lcd-yp4.c).
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#ifndef LCD_REGS_YP3_H
#define LCD_REGS_YP3_H

#include "sl6801.h"

#define LCD_IF_MODE     (LCDC_BASE + 0x08u)
/* Status. Bits 30:29 must both be clear before a transfer starts (which bit
 * means what is unknown); wait for bit 31 after it. */
#define LCD_STATUS      (LCDC_BASE + 0x14u)
#define LCD_STATUS_BUSY 0x60000000u     /* bits 30:29 */
#define LCD_STATUS_DONE 0x80000000u     /* bit 31, write 1 to clear */
/* Transfer control: bits 3:1 the kind of transfer, bits 9:8 the command
 * bytes - 1 */
#define LCD_CONTROL     (LCDC_BASE + 0x20u)
#define LCD_CTRL_START  (1u << 0)
#define LCD_CTRL_WRITE  (1u << 1)       /* clear: read from the panel */
#define LCD_COMMAND     (LCDC_BASE + 0x24u)     /* command byte(s) */
#define LCD_COUNT       (LCDC_BASE + 0x28u)     /* data bytes - 1 */
/* Transmit FIFO (up to 16 bytes can be preloaded per PIO transfer); a
 * word goes out low byte first. Also the DMA destination. */
#define LCD_DATA        (LCDC_BASE + 0x30u)

#endif
