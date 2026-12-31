/* SPDX-License-Identifier: GPL-2.0-or-later */
/* vorbis (libtremor) run from flash. Per-frame code in the arena, picked
 * from a profile of q5 music: IMDCT/FFT, codebook and residue decode,
 * floor, windowing and the bit reader; and the page CRC (ogg_sync_pageseek,
 * the CRC inlined), which from flash takes longer for a page of 1 s, as
 * ffmpeg makes them, than the PCM ring lasts. Left in flash: the trig/window
 * tables (revtab, sincos, vwin: 20 KB) and setup; the heap (codebooks,
 * stream buffers) takes the rest of the arena plus the playback memory
 * lent while it plays (HAVE_CODEC_EXTRA_BUFFER). */
#define XIP_HOT_SECTIONS \
    *(.text.ff_imdct_half*) \
    *(.text.ff_fft_calc_c*) \
    *(.text.TRANSFORM*) \
    *(.text.pass*) \
    *(.text.fft4*) \
    *(.text.fft8*) \
    *(.text.fft16*) \
    *(.text.fft32*) \
    *(.text.fft64*) \
    *(.text.fft128*) \
    *(.text.fft256*) \
    *(.text.fft512*) \
    *(.text.fft1024*) \
    *(.text.fft2048*) \
    *(.rodata.fft_dispatch*) \
    *(.text.vorbis_book_decode*) \
    *(.text.decode_packed_*) \
    *(.text.bisect_codelist*) \
    *(.text.ff_vector_fmul_window_c*) \
    *(.text.mapping0_inverse*) \
    *(.text.res1_inverse*) \
    *(.text.res2_inverse*) \
    *(.text._01inverse*) \
    *(.text.floor1_inverse*) \
    *(.text.render_line*) \
    *(.text.vorbis_synthesis_blockin*) \
    *(.text.oggpack_*) \
    *(.rodata.FLOOR_fromdB_LOOKUP*) \
    *(.text.ogg_sync_pageseek*) \
    XIP_HOT_SL6806

/* SL6806, where the arena has room: a track's setup (header and codebook
 * unpack and sort, floor and residue setup, the allocator), from flash longer
 * than the ring holds at a gapless track change: with the allocator and the
 * headers there 210 ms, here 110-130 (q10, Shamrock). */
#if SL6801_CHIP == 6806
#define XIP_HOT_SL6806 \
    *(.text.vorbis_staticbook_unpack*) \
    *(.text._float32_unpack*) \
    *(.text._make_decode_ready*) \
    *(.text.VFLOAT_*) \
    *(.text._ilog*) \
    *(.text.sort32a*) \
    *(.text.floor1_look*) \
    *(.text.res0_look*) \
    *(.text.mapping0_look*) \
    *(.text.malloc_ex*) \
    *(.text.free_ex*) \
    *(.text.realloc_ex*) \
    *(.text.calloc_ex*) \
    *(.text.tlsf_*) \
    *(.text.ms_bit*) \
    *(.text.ls_bit*) \
    *(.text.set_bit*) \
    *(.text.clear_bit*) \
    *(.text.MAPPING_*) \
    *(.text.ogg_malloc*) \
    *(.text.ogg_calloc*) \
    *(.text.ogg_free*) \
    *(.text.vorbis_synthesis_headerin*) \
    *(.text.floor1_unpack*) \
    *(.text.res0_unpack*) \
    *(.text.mapping0_unpack*)
#else
#define XIP_HOT_SL6806
#endif

#include "codec-xip.lds"
