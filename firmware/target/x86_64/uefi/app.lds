#include "config.h"
#include "cpu.h"

OUTPUT_FORMAT("elf64-x86-64")
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)
STARTUP(target/x86_64/uefi/crt0.o)

/* End of the audio buffer, where the codec buffer starts */
#define ENDAUDIOADDR (DRAM_END - PLUGIN_BUFFER_SIZE - CODEC_SIZE)

/* The first page is left free for the PE headers, see tools/mkuefi.sh */
MEMORY
{
    DRAM : ORIGIN = DRAM_BASE + 0x1000, LENGTH = DRAM_SIZE - 0x1000
}

SECTIONS
{
    .text :
    {
        loadaddress = .;
        _loadaddress = .;
        KEEP(*(.startup.text));
        *(.text*);
        *(.init*);
        *(.icode*);
    } > DRAM

    .rodata ALIGN(0x1000) :
    {
        *(.rodata*);
        *(.irodata*);
    } > DRAM

    .data ALIGN(0x1000) :
    {
        *(.data*);
        *(.idata*);
    } > DRAM

    /* Sections below have no data; firmware zero-fills them on load. */

    .bss ALIGN(0x1000) (NOLOAD) :
    {
        _bssbegin = .;
        *(.bss*);
        *(.ibss*);
        *(COMMON);
        _bssend = ALIGN(16);
    } > DRAM

    .stack ALIGN(0x1000) (NOLOAD) :
    {
        stackbegin = .;
        . += UEFI_STACKSIZE;
        stackend = .;
    } > DRAM

    _end = .;

    .abuf ALIGN(0x1000) (NOLOAD) :
    {
        audiobuffer = .;
    } > DRAM

    .cbuf ENDAUDIOADDR (NOLOAD) :
    {
        audiobufend = .;
        codecbuf = .;
        . += CODEC_SIZE;
    } > DRAM

    .pbuf (NOLOAD) :
    {
        pluginbuf = .;
        . += PLUGIN_BUFFER_SIZE;
    } > DRAM

    /DISCARD/ :
    {
        *(.eh_frame);
        *(.note.gnu.property);
        *(.comment);
        *(.rela.dyn);
    }
}

ASSERT(codecbuf == ENDAUDIOADDR, "codec buffer misplaced")
