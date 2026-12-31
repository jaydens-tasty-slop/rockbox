#ifndef MPEG2DEC_CONFIG_H
#define MPEG2DEC_CONFIG_H

#define ATTRIBUTE_ALIGNED_MAX 16

/* The Lark players' plugins share ~2.5 MB of PSRAM: the chunk buffer
 * holds a slice at a time, a row of macroblocks (under 9 KB at 352 pixels) */
#if (defined(TS17_LARK) || defined(TS28_LARK)) && !defined(MPEG2_CHUNK_SIZE) /* no config.h here */
#define MPEG2_CHUNK_SIZE (64*1024)
#endif

#ifdef HAVE_LCD_COLOR
#define MPEG2_COLOR 1
#define MPEG2_COMPONENTS 3
#else
#define MPEG2_COLOR 0
#define MPEG2_COMPONENTS 1
#endif

#endif /* MPEG2DEC_CONFIG_H */
