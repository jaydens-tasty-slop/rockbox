#ifndef OS_TYPES_H
#define OS_TYPES_H
#include "codeclib.h"
#include <stdint.h>
#include <tlsf.h>

#ifdef HAVE_DEVLOG
/* hundreds of lines at a track's start push all others out of its ring */
#define OGG_DEBUGF(...) do {} while (0)
#else
#define OGG_DEBUGF DEBUGF
#endif

static inline void ogg_malloc_init(void)
{
    size_t bufsize;
    void* buf = ci->codec_get_buffer(&bufsize);
#if defined(SL6801_FAMILY) || CONFIG_CPU == LARK
    /* RAM survives a reset, and with it the pool of a track that one cut
     * off: init_memory_pool() would take it for initialised */
    destroy_memory_pool(buf);
#endif
    init_memory_pool(bufsize, buf);
#ifdef HAVE_CODEC_EXTRA_BUFFER
    size_t extra_size;
    void *extra = ci->codec_get_extra_buffer(&extra_size);
    if (extra)
        add_new_area(extra, extra_size, buf);
#endif
}

static inline void ogg_malloc_destroy(void)
{
    size_t bufsize;
    void* buf = ci->codec_get_buffer(&bufsize);
    destroy_memory_pool(buf);
}

static inline void *_ogg_malloc(size_t size)
{
    void* x = tlsf_malloc(size);
    OGG_DEBUGF("ogg_malloc %zu = %p\n", size, x);
    return x;
}

static inline void *_ogg_calloc(size_t nmemb, size_t size)
{
    void *x = tlsf_calloc(nmemb, size);
    OGG_DEBUGF("ogg_calloc %zu %zu\n", nmemb, size);
    return x;
}

static inline void *_ogg_realloc(void *ptr, size_t size)
{
    void *x = tlsf_realloc(ptr, size);
    OGG_DEBUGF("ogg_realloc %p %zu = %p\n", ptr, size, x);
    return x;
}

static inline void _ogg_free(void* ptr)
{
    OGG_DEBUGF("ogg_free %p\n", ptr);
    tlsf_free(ptr);
}

typedef int16_t ogg_int16_t;
typedef uint16_t ogg_uint16_t;
typedef int32_t ogg_int32_t;
typedef uint32_t ogg_uint32_t;
typedef int64_t ogg_int64_t;
#endif /* OS_TYPES_H */

