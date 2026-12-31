/*
 * malloc.c: safe wrappers around malloc, realloc, free, strdup
 */

#include <stdlib.h>
#include <string.h>
#include "src/puzzles.h"
#ifdef HAVE_MODERN_PLUGINS
#include "touch/memory.h"
#endif

/*
 * smalloc should guarantee to return a useful pointer - Halibut
 * can do nothing except die when it's out of memory anyway.
 */

int allocs = 0;
int frees = 0;

/* We don't load as an overlay anymore, so the audiobuf should always
 * be available. */
bool audiobuf_available = true;

#ifdef HAVE_MODERN_PLUGINS
void *take_audiobuf(size_t *size)
{
    if(!audiobuf_available)
        return NULL;

#ifdef PUZZLES_TOUCH
    /* music plays on beside the puzzles there */
    if(rb->audio_status() && !music_refused)
        music_refused =
            !rb->yesno_pop_confirm("Stop the music to make room for this puzzle?");
    if(rb->audio_status() && music_refused)
        return NULL;
#endif

    if(rb->audio_status())
        rb->audio_stop();

    audiobuf_available = false;
    return rb->plugin_get_audio_buffer(size);
}
#endif

static bool grab_audiobuf(void)
{
#ifdef HAVE_MODERN_PLUGINS
    size_t sz;
    void *audiobuf = take_audiobuf(&sz);

    if(!audiobuf)
        return false;
#else
    if(!audiobuf_available)
        return false;

    if(rb->audio_status())
        rb->audio_stop();

    size_t sz;

    void *audiobuf = rb->plugin_get_audio_buffer(&sz);
    extern char *giant_buffer;
#endif

#if 0
    /* Try aligning if tlsf crashes in add_new_area().  This is
     * disabled now since things seem to work without it. */
    void *old = audiobuf;

    /* I'm sorry. */
    audiobuf = (void*)((int) audiobuf & ~0xff);
    audiobuf += 0x100;

    sz -= audiobuf - old;
#endif

#ifdef HAVE_MODERN_PLUGINS
    heap_add(audiobuf, sz);
#else
    add_new_area(audiobuf, sz, giant_buffer);
    audiobuf_available = false;
#endif
    return true;
}

#if defined(HAVE_PLUGIN_REPAIRS) && !defined(HAVE_MODERN_PLUGINS)
/* Some puzzles take many seconds to make */
void let_time_pass(void)
{
    static long yielded;

    if (*rb->current_tick == yielded)
        return;
    yielded = *rb->current_tick;
    rb->yield();
}
#endif

#ifdef HAVE_MODERN_PLUGINS
#define fatal(message)  out_of_memory()
#define more_memory()   (free_some_memory() || use_menus_memory() || \
                         grab_audiobuf())
#else
#define more_memory()   grab_audiobuf()
#endif

void *smalloc(size_t size) {
    void *p;
#if defined(HAVE_MODERN_PLUGINS) || defined(HAVE_PLUGIN_REPAIRS)
    let_time_pass();
#endif
    p = malloc(size);
    //LOGF("allocs: %d", ++allocs);
    if (!p)
    {
        if(more_memory())
            return smalloc(size);
        fatal("out of memory");
    }
    return p;
}

/*
 * sfree should guaranteeably deal gracefully with freeing NULL
 */
void sfree(void *p) {
    if (p) {
        ++frees;
        //LOGF("frees: %d, total outstanding: %d", frees, allocs - frees);
        free(p);
    }
}

/*
 * srealloc should guaranteeably be able to realloc NULL
 */
void *srealloc(void *p, size_t size) {
    void *q;
    if (p) {
	q = realloc(p, size);
    } else {
        //LOGF("allocs: %d", ++allocs);
	q = malloc(size);
    }
    if (!q)
    {
        if(more_memory())
            return srealloc(p, size);
        fatal("out of memory");
    }
    return q;
}

/*
 * dupstr is like strdup, but with the never-return-NULL property
 * of smalloc (and also reliably defined in all environments :-)
 */
char *dupstr(const char *s) {
    char *r = smalloc(1+strlen(s));
    strcpy(r,s);
    return r;
}
