/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox Project
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "efi.h"
#include <stdarg.h>
#include <stdio.h>

uint64_t uefi_tsc_per_us = 1000;

#define COM1 0x3f8

static inline void outb(uint16_t port, uint8_t val)
{
    asm volatile ("outb %0, %1" : : "a" (val), "Nd" (port));
}

static inline uint8_t inb(uint16_t port)
{
    uint8_t val;
    asm volatile ("inb %1, %0" : "=a" (val) : "Nd" (port));
    return val;
}

static void serial_init(void)
{
    outb(COM1 + 1, 0x00);   /* no interrupts */
    outb(COM1 + 3, 0x80);   /* DLAB on */
    outb(COM1 + 0, 0x01);   /* 115200 baud */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);   /* 8N1 */
    outb(COM1 + 2, 0xc7);   /* FIFO on */
}

static void serial_putc(char c)
{
    for (int i = 0; i < 100000 && !(inb(COM1 + 5) & 0x20); i++)
        ;
    outb(COM1, c);
}

void uefi_serial_puts(const char *s)
{
    for (; *s; s++)
    {
        if (*s == '\n')
            serial_putc('\r');
        serial_putc(*s);
    }
}

void uefi_serial_printf(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    uefi_serial_puts(buf);
}

static void calibrate_tsc(void)
{
    uint64_t start = rdtsc();
    efi_bs->stall(10000);
    uint64_t ticks = (rdtsc() - start) / 10000;
    if (ticks > 0)
        uefi_tsc_per_us = ticks;
}

void system_init(void)
{
    serial_init();
    uefi_serial_puts("Rockbox " MODEL_NAME " starting\n");

    /* Firmware resets the machine after 5 minutes unless disarmed */
    efi_bs->set_watchdog_timer(0, 0, 0, NULL);

    /* The text console shares the framebuffer with us */
    efi_system_table->con_out->enable_cursor(efi_system_table->con_out, 0);
    efi_system_table->con_out->clear_screen(efi_system_table->con_out);

    calibrate_tsc();
}

void system_reboot(void)
{
    efi_rt->reset_system(EfiResetCold, EFI_SUCCESS, 0, NULL);
    while (1)
        asm volatile ("cli; hlt");
}

void system_exception_wait(void)
{
    while (1)
        asm volatile ("hlt");
}

/* Called unconditionally by main() on native targets */
void i2c_init(void)
{
}

void adc_init(void)
{
}

int system_memory_guard(int newmode)
{
    (void)newmode;
    return 0;
}

void uefi_power_off(void)
{
    efi_rt->reset_system(EfiResetShutdown, EFI_SUCCESS, 0, NULL);
    system_exception_wait();
}
