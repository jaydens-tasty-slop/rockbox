/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The puzzles' heap: all the memory plugins may use, less the stack, and what
 * happens when a puzzle needs more than that. */
#ifndef PUZZLES_MEMORY_H
#define PUZZLES_MEMORY_H

#include <stdbool.h>
#include <stddef.h>

#define KIND_LENGTH 80          /* a game's parameters as text */

/* Returns the size of the largest part. Nothing can be allocated before
 * heap_clear(). */
size_t heap_open(void);
/* Take the thread's stack out of it, for good. NULL: the rest would be too
 * little for any puzzle, and there is no heap. */
long *heap_take_stack(size_t size);
/* Forget all that was allocated */
void heap_clear(void);
/* More memory for it (rbmalloc.c: the music's) */
void heap_add(void *start, size_t size);
/* The music's memory, after its question if music plays; NULL: "no", or it is
 * taken already (rbmalloc.c) */
void *take_audiobuf(size_t *size);
/* "no" was the answer, which holds for the rest of what was being done. The
 * question has said "Cancelled": no other message is needed. */
extern bool music_refused;
/* How much a puzzle can have, or SIZE_MAX if the music's can be added */
size_t heap_size(void);

/* A PC wants the card, and the puzzle's thread has ended for it: the disk needs
 * memory, so the music's goes back before the event is answered. For good. */
void heap_give_to_usb(void);

/* Do something that allocates. false: memory ran out half way; what it
 * allocated is lost until heap_clear(). */
bool with_memory(void (*work)(void));
/* The same, and the work ends once `stop_asked`, which it asks all the time */
enum work_end { WORK_DONE, WORK_OUT_OF_MEMORY, WORK_REFUSED, WORK_STOPPED };
enum work_end with_memory_until(void (*work)(void), bool (*stop_asked)(void));
/* Called often in long work, for that; it lets other threads run too */
void let_time_pass(void);
/* At the end of such work: enough must be left for menus and settings, which
 * can't be broken off like this */
void leave_memory_for_menus(void);
/* rbmalloc.c: that memory, when there is no other. false: it is in use. */
bool use_menus_memory(void);
/* rbmalloc.c: there is none left. Doesn't return. */
void out_of_memory(void);
/* The front end's, after "no" with too little left even to go back to its menu:
 * the end of the plugin, without a message. Doesn't return. */
void leave_quietly(void);
/* The front end's: free what can be made again. false: nothing. */
bool free_some_memory(void);

#endif
