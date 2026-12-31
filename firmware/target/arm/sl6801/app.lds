/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "cpu.h"

#ifdef HAVE_EXACT_MODULE_API
#include "module_build_id.lds"
#endif

ENTRY(yp3_link_only_entry)
OUTPUT_FORMAT(elf32-littlearm)
OUTPUT_ARCH(arm)
STARTUP(target/arm/sl6801/yp3/crt0.o)

/* Flash: XIP code at SL6801_FLASH_BASE (flash offset 0x10000). The stock
 * bootloader copies the first 4 KiB of FIRM ([0xE430, 0xF430) in flash, filled
 * by the packager from the start of .text) to SRAM 0x804c00 and runs it.
 * RAM: core data/bss/stacks from 0x804c00 up to the shared codec/plugin
 * arena at SL6801_MODULE_BASE; the top YP3_DIAG_RETAINED_BYTES hold records
 * that survive a watchdog reset.
 * SL6806: FIRM at flash offset 0x10000, its copied prefix at 0x10430 and XIP
 * code from 0x12000 (SL6801_FLASH_BASE); in its 1 MiB of SRAM the core and
 * its heap run up to the framebuffer (FB_RAM), under the arena. */
#if SL6801_CHIP == 6806
#define CORE_RAM_END SL6806_FB_BASE
#else
#define CORE_RAM_END SL6801_MODULE_BASE
#endif
MEMORY
{
#ifdef HAVE_XIP_CODECS
    FLASH (rx) : ORIGIN = SL6801_FLASH_BASE,
                 LENGTH = XIP_CODEC_AREA_START - SL6801_FLASH_BASE
#else
    FLASH (rx) : ORIGIN = SL6801_FLASH_BASE, LENGTH = SL6801_FLASH_SIZE
#endif
    RAM (rw) : ORIGIN = SL6801_CORE_RAM_BASE,
               LENGTH = CORE_RAM_END - SL6801_CORE_RAM_BASE
    RETAINED (rw) : ORIGIN = SL6801_RAM_BASE + SL6801_RAM_SIZE
                             - YP3_DIAG_RETAINED_BYTES,
                    LENGTH = YP3_DIAG_RETAINED_BYTES
#if SL6801_CHIP == 6806
    FB_RAM (rw) : ORIGIN = SL6806_FB_BASE, LENGTH = SL6806_FB_BYTES
#endif
}

/* Core functions run from SRAM instead of uncached XIP flash, as
 * F(archive, member, function). The core is built with -ffunction-sections:
 * each one's .text.<function> (and its clones' .text.<function>.*) goes to
 * .data, which crt0 copies to SRAM, and the rest of its object's code to
 * .text_rest. The link fails if one matched nothing (renamed, moved to
 * another file, inlined away); static functions the compiler inlines into
 * these need no entry. Code that must run from SRAM wherever it is built
 * still uses ICODE_ATTR.
 * - text rendering hot paths: font cache, glyph widths, UTF-8, bidi;
 * - directory scans (long-name parsing, path walk): every lookup parses
 *   whole directories without a dircache; from uncached flash one lookup
 *   in a 136-entry folder took ~150 ms;
 * - software volume, which scales each 4 KiB chunk in the DMA interrupt:
 *   from flash 7.4 ms a chunk (32% of the CPU at 192 MHz, interrupts off);
 * - per-sample DSP stages: from flash the EQ, bass enhancement, fatigue
 *   reduction and compressor stuttered, and the gain (replaygain, the EQ's
 *   precut) took half the CPU. */
#ifdef HAVE_SW_VOLUME_CONTROL
#define SRAM_SW_VOLUME(F) \
    F(libfirmware.a, pcm_sw_volume.o, pcm_scale_buffer_cut) \
    F(libfirmware.a, pcm_sw_volume.o, pcm_scale_buffer_boost) \
    F(libfirmware.a, pcm_sw_volume.o, pcm_scale_buffer_trans) \
    F(libfirmware.a, pcm_sw_volume.o, pcm_play_dma_status_callback_int_swvol)
#else
#define SRAM_SW_VOLUME(F)
#endif
/* SL6806: qsort, which Tremor's codebook setup calls for every codebook:
 * from flash it was a quarter of a q10 file's ~0.7 s start, longer than
 * the PCM ring holds at a gapless track change.
 * Dithering and crossfeed: 612 bytes, which from flash took 35 to 80 % of
 * the CPU, so nearly every codec stuttered with them.
 * Stereo width, mono and karaoke: 318 bytes; from flash, width took 24 % of
 * the CPU and mono 13 %. */
#if SL6801_CHIP == 6806
#define SRAM_SL6806(F) \
    F(librbcodec.a, dsp_sample_output.o, sample_output_dithered) \
    F(librbcodec.a, crossfeed.o, crossfeed_process) \
    F(librbcodec.a, crossfeed.o, crossfeed_meier_process) \
    F(librbcodec.a, dsp_arm.o, channel_mode_proc_custom) \
    F(librbcodec.a, dsp_arm.o, channel_mode_proc_mono) \
    F(librbcodec.a, dsp_arm.o, channel_mode_proc_karaoke) \
    F(libfirmware.a, qsort.o, qsort) \
    F(libfirmware.a, qsort.o, med3) \
    F(libfirmware.a, qsort.o, swapfunc)
#else
#define SRAM_SL6806(F)
#endif
/* SL6801: the scheduler's helpers in queue_send's stretch with interrupts
 * off, from its wakeup of the receiver to the end of switch_thread. From
 * flash it took up to 180 us, longer than the DAC's FIFO lasts (~145 us):
 * the sound's next block came late. */
#if SL6801_CHIP != 6806
#define SRAM_SCHEDULER(F) \
    F(libfirmware.a, thread.o, prio_add_entry) \
    F(libfirmware.a, thread.o, prio_subtract_entry) \
    F(libfirmware.a, thread.o, priobit_ffs) \
    F(libfirmware.a, thread.o, __bitarray_set_bit) \
    F(libfirmware.a, thread.o, core_schedule_wakeup) \
    F(libfirmware.a, thread.o, core_rtr_add) \
    F(libfirmware.a, thread.o, core_rtr_remove) \
    F(libfirmware.a, linked_list.o, lldc_insert_last) \
    F(libfirmware.a, linked_list.o, lldc_remove)
#else
#define SRAM_SCHEDULER(F)
#endif
/* Speech: the voice decoder and its DSP path. From flash speex took
 * ~125 ms for a 20 ms frame (SL6806), so voice crawled and, above the codec,
 * starved the music; from SRAM 3.1 ms, the DSP 0.36 ms. The library's
 * code moves whole (SRAM_VOICE_OBJECTS); its tables stay in flash.
 * dsp_process and resample_process also run 48 kHz music's resampling. */
#ifndef HAVE_NO_VOICE
#define SRAM_VOICE(F) \
    F(librbcodec.a, dsp_core.o, dsp_process) \
    F(librbcodec.a, resample.o, resample_process)
#define SRAM_VOICE_OBJECTS *libspeex-voice.a:*
#else
#define SRAM_VOICE(F)
#define SRAM_VOICE_OBJECTS
#endif
#if LCD_DEPTH == 1
#define LCD_DRIVER_OBJECT lcd-1bit-vert.o
#elif defined(HAVE_LCD_PALETTE)
#define LCD_DRIVER_OBJECT lcd-palette.o
#else
#define LCD_DRIVER_OBJECT lcd-16bit.o
#endif
#define SRAM_FUNCTIONS(F) \
    /* text rendering */ \
    F(libfirmware.a, bidi.o, bidi_l2v) \
    F(libfirmware.a, font.o, font_get_width) \
    F(libfirmware.a, font.o, font_get_bits) \
    F(libfirmware.a, font_cache.o, search) \
    F(libfirmware.a, font_cache.o, font_cache_get) \
    F(libfirmware.a, lru.o, lru_touch) \
    F(libfirmware.a, lru.o, lru_data) \
    F(libfirmware.a, unicode.o, utf8length) \
    F(libfirmware.a, unicode.o, utf8decode) \
    F(libfirmware.a, LCD_DRIVER_OBJECT, lcd_putsxyofs) \
    /* directory scans */ \
    F(libfirmware.a, disk_cache.o, dc_cache_probe) \
    F(libfirmware.a, file_internal.o, open_path_component) \
    F(libfirmware.a, unicode.o, utf8_ucs_get_extra_bytes_count) \
    F(libfirmware.a, unicode.o, utf8encode_internal) \
    F(libfirmware.a, unicode.o, utf8encode) \
    F(libfirmware.a, fat.o, parse_short_direntry) \
    F(libfirmware.a, fat.o, longent_char_next) \
    F(libfirmware.a, fat.o, fatlong_parse_start) \
    F(libfirmware.a, fat.o, get_next_cluster32) \
    F(libfirmware.a, fat.o, fat_seek) \
    F(libfirmware.a, fat.o, fat_readdir) \
    SRAM_SW_VOLUME(F) \
    /* interrupts off for a shorter time */ \
    SRAM_SCHEDULER(F) \
    /* DSP stages */ \
    F(librbcodec.a, dsp_filter.o, filter_process) \
    F(librbcodec.a, dsp_filter.o, dequeue) \
    F(librbcodec.a, dsp_filter.o, enqueue) \
    F(librbcodec.a, compressor.o, compressor_process) \
    F(librbcodec.a, pbe.o, pbe_process) \
    F(librbcodec.a, dsp_arm.o, pga_process) \
    SRAM_SL6806(F) \
    SRAM_VOICE(F)
#define SRAM_OBJECT(archive, member, function) *archive:member
#define SRAM_FUNCTION(archive, member, function) \
        __sram_##function##_begin = .; \
        *archive:member(.text.function .text.function.*) \
        __sram_##function##_end = .;
/* Dev builds: code for .text_rest too, less than 1 KB. The vectors' alignment
 * leaves up to that much unused at the end of the flash, where they need it. */
#ifdef YP3_DEV
#define DEV_OBJECTS *libfirmware.a:dev-yp3.o
#else
#define DEV_OBJECTS
#endif
#define SRAM_MESSAGE(...) #__VA_ARGS__
#define SRAM_CHECK(archive, member, function) \
    ASSERT(__sram_##function##_end > __sram_##function##_begin, \
           SRAM_MESSAGE(function: missing from archive(member)))

/* One segment per area, none holding the ELF headers (by default ld maps
 * them into the lowest segment, which then overlaps others) */
PHDRS
{
    text PT_LOAD;
    data PT_LOAD;
    text_rest PT_LOAD;
    ram PT_LOAD;
    retained PT_LOAD;
#if SL6801_CHIP == 6806
    fb_ram PT_LOAD;
#endif
}
SECTIONS
{
    .text :
    {
        loadaddress = .;
#if defined(YP3_RECOVERY_WATCHDOG)
        KEEP(*(.init.yp3_stock_stub));
        __yp3_early_code_begin = .;
        KEEP(*(.init.yp3_early_recovery_entry));
        KEEP(*(.init.yp3_early_recovery));
        KEEP(*(.init.yp3_recovery_tail));
        __yp3_early_code_end = .;
#endif
        KEEP(*(.init*));
#ifdef HAVE_ALBUMART_CACHE
        /* copied to SRAM for each decode (recorder/row_code.h) */
        . = ALIGN(8);
        __row_code_begin = .;
        *(.text.row_code)
        . = ALIGN(4);
        __scaler_code_begin = .;
        *(.text.scaler_code)
        . = ALIGN(4);
        __scaler_code_end = .;
#endif
        /* the objects of SRAM_FUNCTIONS: their code goes to .data and
         * .text_rest (an input section goes to its first match) */
        *(EXCLUDE_FILE(SRAM_FUNCTIONS(SRAM_OBJECT) SRAM_VOICE_OBJECTS
                       DEV_OBJECTS)
          .text* .rodata* .glue_7*);
        *(.yp3_hal_provider_extra*);
        . = ALIGN(4);
    } > FLASH :text
    .vectors : ALIGN(1024)
    {
        KEEP(*(.vectors.arm));
        KEEP(*(.vectors.platform));
    } > RAM AT> FLASH :data
    __vectors_load = LOADADDR(.vectors);
    .data : ALIGN(4)
    {
        _databegin = .;
        /* Code that must run from SRAM while XIP is unavailable or
         * reconfigured. */
        __yp3_nor_clock_ramcode_begin = .;
        KEEP(*(.yp3_nor_clock_ramcode))
        __yp3_nor_clock_ramcode_end = .;
        *(.data*);
        *(.idata*);
        *(.irodata*);
        /* ICODE_ATTR code (SD read core): runs from SRAM, copied by crt0. */
        *(.icode*);
        SRAM_FUNCTIONS(SRAM_FUNCTION)
#ifndef HAVE_NO_VOICE
        __sram_voice_begin = .;
        *libspeex-voice.a:*(.text*);
        __sram_voice_end = .;
#endif
        . = ALIGN(4);
        _dataend = .;
    } > RAM AT> FLASH
    _datacopy = LOADADDR(.data);
    /* the rest of the code of SRAM_FUNCTIONS' objects, and DEV_OBJECTS' */
    .text_rest : ALIGN(4)
    {
        *(.text*);
        . = ALIGN(4);
    } > FLASH :text_rest
    .bss (NOLOAD) : ALIGN(4)
    {
        _bssbegin = .;
        *(.bss*);
        *(.ibss*);
        *(COMMON);
        . = ALIGN(4);
        _bssend = .;
    } > RAM :ram
#if SL6801_CHIP != 6806
    .framebuffer (NOLOAD) : ALIGN(4)
    {
        *(.framebuffer);
    } > RAM
#endif
    .stack (NOLOAD) : ALIGN(8)
    {
        irqstackbegin = .;
#ifdef HAVE_BLUETOOTH
        /* Bluetooth's media tick (SysTick), its scheduler line and IRQ 26
         * nest: >= 1.7 KiB worst case by static analysis */
        . += 0x800;
#else
        . += 0x400;
#endif
        irqstackend = .;
        stackbegin = .;
#if SL6801_CHIP == 6806
        /* main thread: theme loads reach 91% of 6 KiB at 240 px wide
         * (read_bmp_fd's row buffer grows with the panel) */
        . += 0x2000;
#elif defined(YP3_VARIANT_T28M)
        /* main thread: a theme load reads 240 px bitmap rows on the stack
         * (read_bmp_fd's row buffer): 5.1 KiB peak measured */
        . += 0x1c00;
#else
        . += 0x1800;                    /* main thread: 2.6 KiB peak
                                           measured */
#endif
        stackend = .;
    } > RAM
    .yp3_fault_emergency (NOLOAD) : ALIGN(8)
    {
        __yp3_fault_emergency_stack_begin = .;
        . += 0x100;
        __yp3_fault_emergency_stack_end = .;
    } > RAM
    audiobuffer = ALIGN(., 4);
    audiobufend = CORE_RAM_END;
    codecbuf = SL6801_MODULE_BASE;
    pluginbuf = SL6801_PLUGIN_BASE;
    .yp3_retained (NOLOAD) : ALIGN(8)
    {
        __yp3_fault_noinit_begin = .;
        KEEP(*(.noinit.fault_record));
        __yp3_fault_noinit_end = .;
        KEEP(*(.noinit.dev_log));
        KEEP(*(.noinit.yp3_run_marker));
    } > RETAINED :retained
#if SL6801_CHIP == 6806
    .framebuffer (NOLOAD) : ALIGN(4)
    {
        *(.framebuffer);
    } > FB_RAM :fb_ram
#endif
    __framebuffer_begin = ADDR(.framebuffer);
    __framebuffer_end = ADDR(.framebuffer) + SIZEOF(.framebuffer);
    __data_bytes = _dataend - _databegin;
    __bss_bytes = _bssend - _bssbegin;
    __framebuffer_bytes = SIZEOF(.framebuffer);
    _flashend = ADDR(.text_rest) + SIZEOF(.text_rest);
#ifdef HAVE_XIP_CODECS      /* for package.py and the dev tools */
    __xip_codec_area = XIP_CODEC_AREA_START;
    __xip_codec_area_end = XIP_CODEC_AREA_START + XIP_CODEC_AREA_SIZE;
#endif
    /DISCARD/ : { *(.eh_frame*); *(.ARM.exidx*); *(.ARM.extab*); }
}
EXTERN(__vectors_arm);
EXTERN(__vectors_platform);
EXTERN(main);
/* Pull the fault entry archive member before vector weak defaults bind. */
EXTERN(yp3_fault_unhandled_entry);
ASSERT(yp3_stock_stub_entry == loadaddress,
       "copied stub must start FIRM text");
ASSERT(yp3_link_only_entry == loadaddress,
       "ELF entry must be the copied stub");
ASSERT(yp3_native_xip_entry < loadaddress + 0x1000,
       "XIP entry outside copied prefix");
#if defined(YP3_RECOVERY_WATCHDOG)
ASSERT(__yp3_early_code_end <= loadaddress + 0xbf0,
       "early recovery code overlaps the copied prefix's temporary stack");
#endif
#if SL6801_CHIP == 6806 && defined(YP3_DEV_CONFIG_OFFSET)
ASSERT(_flashend <= SL6801_XIP_BASE + YP3_DEV_CONFIG_OFFSET,
       "image overlaps the dev run config");
#ifdef HAVE_XIP_CODECS
ASSERT(SL6801_XIP_BASE + YP3_DEV_CONFIG_OFFSET + 0x1000 <= XIP_CODEC_AREA_START,
       "dev run config overlaps the codec flash area");
#endif
#endif
#if defined(HAVE_XIP_CODECS) && defined(FLASH_LANGUAGE_ADDR)
ASSERT(XIP_CODEC_AREA_START + XIP_CODEC_AREA_SIZE <= FLASH_LANGUAGE_ADDR,
       "codec flash area overlaps the language slot");
#endif
ASSERT(audiobuffer <= audiobufend, "core exceeds SRAM budget");
ASSERT((ADDR(.vectors) & 1023) == 0, "vector table must be 1024-byte aligned");
ASSERT((__vectors_load & 1023) == 0, "flash vectors must be VTOR aligned");
ASSERT((__vectors_platform - ADDR(.vectors)) == 64,
       "platform vectors follow 16 core vectors");
ASSERT(SIZEOF(.vectors) == 576, "expected 16 core and 128 platform vectors");
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
ASSERT(CODEC_SIZE == PLUGIN_BUFFER_SIZE, "shared arena sizes differ");
#else
ASSERT(SL6801_PLUGIN_BASE + PLUGIN_BUFFER_SIZE == SL6801_MODULE_BASE,
       "plugin arena not under the codec arena");
#endif
ASSERT(SL6801_MODULE_BASE + CODEC_SIZE + YP3_DIAG_RETAINED_BYTES
       == SL6801_RAM_BASE + SL6801_RAM_SIZE,
       "module arena exceeds SRAM");
ASSERT(__yp3_fault_noinit_end - __yp3_fault_noinit_begin == 128,
       "fault record ABI changed");
ASSERT((__yp3_fault_emergency_stack_begin & 7) == 0, "fault stack alignment");
SRAM_FUNCTIONS(SRAM_CHECK)
#ifndef HAVE_NO_VOICE
ASSERT(__sram_voice_end - __sram_voice_begin > 0x2000,
       "the voice decoder is not in SRAM (SRAM_VOICE_OBJECTS)");
#endif
