/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Peripheral interrupt handlers named in the vector table (crt0-lark.S).
 * Included from system-arm-micro.c so that unused ones alias UIE. */

void wdt_irq_handler(void) ATTR_IRQ_HANDLER;
void timer0_irq_handler(void) ATTR_IRQ_HANDLER;
void timer1_irq_handler(void) ATTR_IRQ_HANDLER;
void rtc_irq_handler(void) ATTR_IRQ_HANDLER;
void usb_irq_handler(void) ATTR_IRQ_HANDLER;
void sd0_irq_handler(void) ATTR_IRQ_HANDLER;
void sd1_irq_handler(void) ATTR_IRQ_HANDLER;
void i2c0_irq_handler(void) ATTR_IRQ_HANDLER;
void i2c1_irq_handler(void) ATTR_IRQ_HANDLER;
void uart0_irq_handler(void) ATTR_IRQ_HANDLER;
void uart1_irq_handler(void) ATTR_IRQ_HANDLER;
void dma0_irq_handler(void) ATTR_IRQ_HANDLER;
void dma2_irq_handler(void) ATTR_IRQ_HANDLER;
void dma3_irq_handler(void) ATTR_IRQ_HANDLER;
void dma4_irq_handler(void) ATTR_IRQ_HANDLER;
void dma5_irq_handler(void) ATTR_IRQ_HANDLER;
void dma6_irq_handler(void) ATTR_IRQ_HANDLER;
void dma7_irq_handler(void) ATTR_IRQ_HANDLER;
void dma8_irq_handler(void) ATTR_IRQ_HANDLER;
void gpio_irq_handler(void) ATTR_IRQ_HANDLER;
void dac_irq_handler(void) ATTR_IRQ_HANDLER;
void lcd_irq_handler(void) ATTR_IRQ_HANDLER;
void pmuadc_irq_handler(void) ATTR_IRQ_HANDLER;
void bt_irq_handler(void) ATTR_IRQ_HANDLER;
