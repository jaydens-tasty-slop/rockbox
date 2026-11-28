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
#include "lcd.h"
#include "panic.h"
#include "efi.h"
#include <string.h>

/* Rockbox draws into its usual RGB565 frame buffer, which is scaled up by
 * an integer factor and centred on the firmware's (GOP) display. */

extern struct frame_buffer_t lcd_framebuffer_default;

static efi_gop_t *gop;
static uint32_t *fb_base;       /* NULL if the GOP only supports Blt() */
static unsigned fb_pitch;       /* in pixels */
static unsigned scr_w, scr_h;
static unsigned scale;
static unsigned off_x, off_y;
static bool lcd_on;

/* RGB565 -> GOP 32-bit pixel */
static uint32_t pixel_lut[65536];

/* One scaled row, used as a Blt() source */
#define MAX_SCALE 8
static uint32_t row_buf[LCD_WIDTH * MAX_SCALE];

static unsigned mask_shift(uint32_t mask)
{
    unsigned shift = 0;
    while (mask && !(mask & 1))
        mask >>= 1, shift++;
    return shift;
}

static void build_lut(const efi_gop_mode_info_t *info)
{
    unsigned rs, gs, bs;

    switch (info->pixel_format)
    {
    case PixelRedGreenBlueReserved8BitPerColor:
        rs = 0; gs = 8; bs = 16;
        break;
    case PixelBitMask:
        rs = mask_shift(info->red_mask);
        gs = mask_shift(info->green_mask);
        bs = mask_shift(info->blue_mask);
        break;
    case PixelBlueGreenRedReserved8BitPerColor:
    default: /* PixelBltOnly: Blt() always takes BGRX */
        rs = 16; gs = 8; bs = 0;
        break;
    }

    for (unsigned i = 0; i < 65536; i++)
    {
        uint32_t r = (i >> 11) & 0x1f, g = (i >> 5) & 0x3f, b = i & 0x1f;
        r = (r << 3) | (r >> 2);
        g = (g << 2) | (g >> 4);
        b = (b << 3) | (b >> 2);
        pixel_lut[i] = (r << rs) | (g << gs) | (b << bs);
    }
}

void lcd_init_device(void)
{
    static const efi_guid_t gop_guid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;

    if (EFI_ERROR(efi_bs->locate_protocol(&gop_guid, NULL, (void **)&gop)))
        panicf("No graphics output");

    const efi_gop_mode_info_t *info = gop->mode->info;
    scr_w = info->horizontal_resolution;
    scr_h = info->vertical_resolution;

    if (info->pixel_format != PixelBltOnly)
    {
        fb_base = (uint32_t *)(uintptr_t)gop->mode->frame_buffer_base;
        fb_pitch = info->pixels_per_scan_line;
    }

    scale = MIN(scr_w / LCD_WIDTH, scr_h / LCD_HEIGHT);
    if (scale < 1)
        scale = 1;
    if (scale > MAX_SCALE)
        scale = MAX_SCALE;
    off_x = (scr_w > LCD_WIDTH * scale) ? (scr_w - LCD_WIDTH * scale) / 2 : 0;
    off_y = (scr_h > LCD_HEIGHT * scale) ? (scr_h - LCD_HEIGHT * scale) / 2 : 0;

    build_lut(info);

    uefi_serial_printf("lcd: %ux%u format %d fb %p pitch %u, scale %u\n",
                       scr_w, scr_h, info->pixel_format, (void *)fb_base,
                       fb_pitch, scale);

    /* Black border around the scaled image */
    uint32_t black = 0;
    gop->blt(gop, &black, EfiBltVideoFill, 0, 0, 0, 0, scr_w, scr_h, 0);

    lcd_on = true;
}

void lcd_update_rect(int x, int y, int width, int height)
{
    if (!lcd_on)
        return;

    if (x < 0)
        width += x, x = 0;
    if (y < 0)
        height += y, y = 0;
    if (x + width > LCD_WIDTH)
        width = LCD_WIDTH - x;
    if (y + height > LCD_HEIGHT)
        height = LCD_HEIGHT - y;
    if (width <= 0 || height <= 0)
        return;

    const fb_data *fb = (const fb_data *)lcd_framebuffer_default.fb_ptr;
    unsigned dst_w = width * scale;

    for (int row = y; row < y + height; row++)
    {
        const fb_data *src = fb + row * LCD_FBWIDTH + x;
        uint32_t *line = row_buf;

        for (int col = 0; col < width; col++)
        {
            uint32_t px = pixel_lut[src[col]];
            for (unsigned i = 0; i < scale; i++)
                *line++ = px;
        }

        unsigned dst_x = off_x + x * scale;
        unsigned dst_y = off_y + row * scale;

        if (fb_base)
        {
            for (unsigned i = 0; i < scale; i++)
                memcpy(fb_base + (dst_y + i) * fb_pitch + dst_x, row_buf,
                       dst_w * sizeof(uint32_t));
        }
        else
        {
            for (unsigned i = 0; i < scale; i++)
                gop->blt(gop, row_buf, EfiBltBufferToVideo, 0, 0,
                         dst_x, dst_y + i, dst_w, 1, 0);
        }
    }
}

void lcd_update(void)
{
    lcd_update_rect(0, 0, LCD_WIDTH, LCD_HEIGHT);
}

bool lcd_active(void)
{
    return lcd_on;
}

void lcd_enable(bool on)
{
    if (on == lcd_on)
        return;

    lcd_on = on;
    if (on)
    {
        lcd_update();
        send_event(LCD_EVENT_ACTIVATION, NULL);
    }
    else
    {
        uint32_t black = 0;
        gop->blt(gop, &black, EfiBltVideoFill, 0, 0, 0, 0, scr_w, scr_h, 0);
    }
}
