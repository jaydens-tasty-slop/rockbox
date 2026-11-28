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

/* ------------------------------------------------------------------------
 * Write-combining the GOP framebuffer.
 *
 * Firmware usually leaves the linear framebuffer mapped uncached (UC), which
 * makes CPU stores to it painfully slow -- a full-screen blit visibly scans
 * down the panel. We retype the framebuffer's pages as write-combining (WC)
 * so the CPU batches the stores into burst writes.
 *
 * WC is forced through the PAT rather than an MTRR: if firmware has a UC MTRR
 * covering the MMIO region the framebuffer lives in, an overlapping WC MTRR
 * loses (UC wins MTRR overlaps), whereas a PAT type of WC yields WC as the
 * effective type regardless of the MTRR. We reprogram one PAT slot to WC and
 * set the PAT-select bits (PWT|PCD|PAT) on the framebuffer's page-table
 * entries, splitting any large pages that map it so unrelated memory keeps
 * its type. The firmware identity-maps memory, so virtual == physical and we
 * can follow CR3 directly. */

#define PG_P       (1ULL << 0)
#define PG_RW      (1ULL << 1)
#define PG_US      (1ULL << 2)
#define PG_PWT     (1ULL << 3)
#define PG_PCD     (1ULL << 4)
#define PG_A       (1ULL << 5)
#define PG_D       (1ULL << 6)
#define PG_PS      (1ULL << 7)    /* page size (PDPTE/PDE): 1 == large page */
#define PG_G       (1ULL << 8)
#define PG_PAT_LRG (1ULL << 12)   /* PAT bit in a large-page entry */
#define PG_PAT_4K  (1ULL << 7)    /* PAT bit in a 4 KiB PTE */
#define PG_NX      (1ULL << 63)

#define ADDR_4K    0x000ffffffffff000ULL   /* bits 51:12 */
#define ADDR_2M    0x000fffffffe00000ULL   /* bits 51:21 */
#define ADDR_1G    0x000fffffc0000000ULL   /* bits 51:30 */

#define IA32_PAT   0x277
#define PAT_SLOT   7              /* selected by PWT|PCD|PAT, programmed to WC */
#define PAT_WC     0x01

static inline uint64_t rdmsr(uint32_t msr)
{
    uint32_t lo, hi;
    asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | lo;
}
static inline void wrmsr(uint32_t msr, uint64_t v)
{
    asm volatile("wrmsr" :: "c"(msr), "a"((uint32_t)v), "d"((uint32_t)(v >> 32)));
}
static inline uint64_t read_cr0(void)
{ uint64_t v; asm volatile("mov %%cr0,%0" : "=r"(v)); return v; }
static inline void write_cr0(uint64_t v)
{ asm volatile("mov %0,%%cr0" :: "r"(v) : "memory"); }
static inline uint64_t read_cr3(void)
{ uint64_t v; asm volatile("mov %%cr3,%0" : "=r"(v)); return v; }
static inline void write_cr3(uint64_t v)
{ asm volatile("mov %0,%%cr3" :: "r"(v) : "memory"); }
static inline void wbinvd(void)
{ asm volatile("wbinvd" ::: "memory"); }
static inline uint64_t irqsave_cli(void)
{ uint64_t f; asm volatile("pushfq; pop %0; cli" : "=r"(f) :: "memory"); return f; }
static inline void irqrestore(uint64_t f)
{ asm volatile("push %0; popfq" :: "r"(f) : "memory", "cc"); }

static inline uint64_t *phys_ptr(uint64_t phys)
{ return (uint64_t *)(uintptr_t)(phys & ADDR_4K); }

/* Allocate one zeroed, identity-mapped page for a new page table. */
static uint64_t *alloc_table(void)
{
    uint64_t addr = 0;
    /* AllocateAnyPages (0), EfiLoaderData (2) */
    if (EFI_ERROR(efi_bs->allocate_pages(0, 2, 1, &addr)) || !addr)
        return NULL;
    uint64_t *p = (uint64_t *)(uintptr_t)addr;
    memset(p, 0, 4096);
    return p;
}

/* Return the 4 KiB PTE mapping va, splitting large pages as needed so the
 * returned entry covers exactly 4 KiB. NULL if va isn't mapped or on OOM. */
static uint64_t *pte_for(uint64_t va)
{
    uint64_t *pml4 = phys_ptr(read_cr3());
    uint64_t *e = &pml4[(va >> 39) & 0x1ff];
    if (!(*e & PG_P))
        return NULL;

    uint64_t *pdpt = phys_ptr(*e);
    e = &pdpt[(va >> 30) & 0x1ff];
    if (!(*e & PG_P))
        return NULL;
    if (*e & PG_PS)                       /* split 1 GiB -> 512 x 2 MiB */
    {
        uint64_t old = *e, *pd = alloc_table();
        if (!pd)
            return NULL;
        uint64_t base = old & ADDR_1G;
        uint64_t keep = old & (PG_RW | PG_US | PG_A | PG_D | PG_G | PG_PWT |
                               PG_PCD | PG_PAT_LRG | PG_NX);
        for (unsigned i = 0; i < 512; i++)
            pd[i] = (base + ((uint64_t)i << 21)) | keep | PG_PS | PG_P;
        *e = ((uint64_t)(uintptr_t)pd) | (old & (PG_RW | PG_US | PG_NX)) | PG_P;
    }

    uint64_t *pd = phys_ptr(*e);
    e = &pd[(va >> 21) & 0x1ff];
    if (!(*e & PG_P))
        return NULL;
    if (*e & PG_PS)                       /* split 2 MiB -> 512 x 4 KiB */
    {
        uint64_t old = *e, *pt = alloc_table();
        if (!pt)
            return NULL;
        uint64_t base = old & ADDR_2M;
        uint64_t keep = old & (PG_RW | PG_US | PG_A | PG_D | PG_G | PG_NX);
        uint64_t type = old & (PG_PWT | PG_PCD);
        if (old & PG_PAT_LRG)             /* large-page PAT (b12) -> 4K PAT (b7) */
            type |= PG_PAT_4K;
        for (unsigned i = 0; i < 512; i++)
            pt[i] = (base + ((uint64_t)i << 12)) | keep | type | PG_P;
        *e = ((uint64_t)(uintptr_t)pt) | (old & (PG_RW | PG_US | PG_NX)) | PG_P;
    }

    uint64_t *pt = phys_ptr(*e);
    return &pt[(va >> 12) & 0x1ff];
}

static void fb_set_write_combining(uint64_t base, uint64_t size)
{
    uint64_t start = base & ~0xfffULL;
    uint64_t end = (base + size + 0xfff) & ~0xfffULL;

    /* Phase 1 (caches on, may call firmware to allocate tables): split the
     * large pages and point the framebuffer PTEs at the WC PAT slot. Firmware
     * maps its own page tables read-only with CR0.WP set, so clear WP for the
     * duration of the edits (ring 0 may then write read-only pages). */
    uint64_t cr0_wp = read_cr0();
    write_cr0(cr0_wp & ~(1ULL << 16));          /* CR0.WP = 0 */
    for (uint64_t va = start; va < end; va += 4096)
    {
        uint64_t *pte = pte_for(va);
        if (!pte)
        {
            write_cr0(cr0_wp);
            uefi_serial_printf("lcd: WC: no mapping at %p, giving up\n",
                               (void *)(uintptr_t)va);
            return;
        }
        *pte = (*pte & ~(PG_PWT | PG_PCD | PG_PAT_4K)) |
               (PG_PWT | PG_PCD | PG_PAT_4K);   /* select PAT slot 7 */
    }
    write_cr0(cr0_wp);                           /* restore CR0.WP */

    /* Phase 2 (caches off, no firmware calls): reprogram the PAT slot to WC
     * and flush, so the retyped pages take effect. */
    uint64_t flags = irqsave_cli();
    uint64_t cr0 = read_cr0();
    write_cr0((cr0 & ~(1ULL << 29)) | (1ULL << 30)); /* CD=1, NW=0 */
    wbinvd();
    uint64_t cr3 = read_cr3();
    write_cr3(cr3);                                   /* flush TLB */

    uint64_t pat = rdmsr(IA32_PAT);
    pat = (pat & ~(0xffULL << (PAT_SLOT * 8))) |
          ((uint64_t)PAT_WC << (PAT_SLOT * 8));
    wrmsr(IA32_PAT, pat);

    wbinvd();
    write_cr3(cr3);                                   /* flush TLB again */
    write_cr0(cr0);
    irqrestore(flags);

    uefi_serial_printf("lcd: framebuffer set write-combining (%llu KiB)\n",
                       (unsigned long long)(size / 1024));
}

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
        fb_set_write_combining(gop->mode->frame_buffer_base,
                               gop->mode->frame_buffer_size);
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
