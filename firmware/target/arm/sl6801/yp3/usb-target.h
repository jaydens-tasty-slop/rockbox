/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef YP3_USB_TARGET_H
#define YP3_USB_TARGET_H

#include <stdbool.h>
#include <stdint.h>
#include "config.h"
#include "cpu.h"

/* The controller's supplies, clocks and PHY pins on, its handlers installed
 * but its interrupts left off. False: its registers can't be used. */
bool yp3_usb_board_prepare(void);
void yp3_usb_board_release(void);
#if SL6801_CHIP == 6806
/* Before any return to the ROM: the USB words as the boot left them */
void yp3_usb_board_restore_boot(void);
#endif
bool yp3_usb_board_vbus_valid(void);
#if SL6801_CHIP == 6806
unsigned usb_drv_frame(void);
#endif
/* controller IRQ41 and DMA IRQ42 */
void yp3_usb_board_irq_enable(bool enable);
/* IRQ42: the controller's DMA engine (usb-drv-yp3.c). */
void yp3_usb_drv_dma_int(void);

enum yp3_usb_controller_stage {
    YP3_USB_CONTROLLER_DISCONNECTED,
    YP3_USB_CONTROLLER_FLUSHED
};
/* The board's part of usb_drv_init(), with SOFTCONN clear and the interrupt
 * sources masked: DISCONNECTED before the endpoint set-up, FLUSHED after the
 * endpoint flushes, before the sources are enabled. Each ends with a wait. */
void yp3_usb_board_controller_stage(enum yp3_usb_controller_stage stage);

/* Controller register access by offset from USB_BASE (sl6801.h). */
#define YP3_USB_READ8(o) (*(volatile uint8_t *)(USB_BASE + (o)))
#define YP3_USB_READ16(o) (*(volatile uint16_t *)(USB_BASE + (o)))
#define YP3_USB_WRITE8(o,v) \
    (*(volatile uint8_t *)(USB_BASE + (o)) = (uint8_t)(v))
#define YP3_USB_WRITE16(o,v) \
    (*(volatile uint16_t *)(USB_BASE + (o)) = (uint16_t)(v))
#define YP3_USB_READ32(o) (*(volatile uint32_t *)(USB_BASE + (o)))
#define YP3_USB_WRITE32(o,v) \
    (*(volatile uint32_t *)(USB_BASE + (o)) = (uint32_t)(v))

#endif
