/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "config.h"
#include "cpu.h"
#ifdef HAVE_EXACT_MODULE_API
#include "module_build_id.lds"
#endif

ENTRY(reset_handler)
OUTPUT_FORMAT(elf32-littlearm)
OUTPUT_ARCH(arm)
STARTUP(target/arm/lark/crt0-lark.o)

/*
 * The image runs in place from NOR at LARK_XIP_BASE (stock's fw0_sys
 * partition, which the boot chain jumps into through the vector table at its
 * start). Its first sector is the rescue stub, which jumps on to Rockbox's
 * vector table right after it. PSRAM is the main memory: data, bss, the
 * buffer heap, codec and plugin buffers. The main SRAM block is IRAM
 * (ICODE/IDATA/IBSS and the exception and main stacks), and on the TS17
 * the next block holds the framebuffer. SRAM block 4 stays out of every
 * region here: what must outlive a reset sits there by address (lark.h).
 */
MEMORY
{
    RESCUE (rx)  : ORIGIN = LARK_XIP_BASE,   LENGTH = LARK_RESCUE_SIZE
    FLASH (rx)   : ORIGIN = LARK_XIP_BASE + LARK_RESCUE_SIZE,
                   LENGTH = LARK_XIP_SIZE - LARK_RESCUE_SIZE
    IRAM (rwx)   : ORIGIN = LARK_RAM0_BASE,  LENGTH = LARK_RAM0_SIZE
    SRAM_FB (rw) : ORIGIN = LARK_RAM1_BASE,  LENGTH = LARK_RAM1_SIZE
    PSRAM (rwx)  : ORIGIN = LARK_PSRAM_BASE, LENGTH = LARK_PSRAM_SIZE
}

EXTERN(rescue_header)

SECTIONS
{
    .rescue :
    {
        KEEP(*(.rescue));
        . = LARK_RESCUE_SIZE;
    } > RESCUE =0xffffffff

    .text :
    {
        loadaddress = .;
        KEEP(*(.vectors.arm));
        KEEP(*(.vectors.platform));
        KEEP(*(.init*));
        *(.text* .rodata* .glue_7*);
        . = ALIGN(4);
    } > FLASH

    .iram : ALIGN(4)
    {
        _iramstart = .;
        *(.icode*);
        *(.irodata*);
        *(.idata*);
        . = ALIGN(4);
        _iramend = .;
    } > IRAM AT> FLASH
    _iramcopy = LOADADDR(.iram);

    .ibss (NOLOAD) : ALIGN(4)
    {
        _iedata = .;
        *(.ibss*);
        . = ALIGN(4);
        _iend = .;
    } > IRAM

    .stack (NOLOAD) : ALIGN(8)
    {
        irqstackbegin = .;
        . += 0x800;
        irqstackend = .;
        stackbegin = .;
        . += 0x2000;
        stackend = .;
    } > IRAM

    .data : ALIGN(4)
    {
        _databegin = .;
        *(.data*);
        . = ALIGN(4);
        _dataend = .;
    } > PSRAM AT> FLASH
    _datacopy = LOADADDR(.data);

    .bss (NOLOAD) : ALIGN(4)
    {
        _bssbegin = .;
        *(.bss*);
        *(COMMON);
        . = ALIGN(4);
        _bssend = .;
    } > PSRAM

    .framebuffer (NOLOAD) : ALIGN(32)
    {
        *(.framebuffer);
    } > SRAM_FB

    audiobuffer = ALIGN(_bssend, 32);
    audiobufend = LARK_PSRAM_BASE + LARK_PSRAM_SIZE - CODEC_SIZE - PLUGIN_BUFFER_SIZE;
    codecbuf = audiobufend;
    pluginbuf = codecbuf + CODEC_SIZE;

    /DISCARD/ : { *(.eh_frame*) *(.ARM.exidx*) *(.ARM.extab*) }
}

ASSERT(rescue_header == LARK_XIP_BASE, "the rescue stub must start the image")
ASSERT(__vectors_arm == LARK_XIP_BASE + LARK_RESCUE_SIZE,
       "Rockbox's vector table must follow the rescue stub")
