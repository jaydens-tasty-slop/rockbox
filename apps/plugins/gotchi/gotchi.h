/* The Tamagotchi P1 behind either front end: its ROM, saves, sound and time.
 * GPL-2.0-or-later, see LICENSE. */
#ifndef GOTCHI_H
#define GOTCHI_H

#include "plugin.h"
#include "gotchi_view.h"

#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define GOTCHI_TOUCH            /* gotchi_touch.c, on lib/ui */
#endif

/* Emulated seconds fast-forwarded at a time while catching up */
#define CATCHUP_CHUNK 4
#define CATCHUP_CHOICES 5
#define AUTOSAVE_SECS 600

#define NO_ROM_TEXT "The Tamagotchi P1 ROM is missing or wrong."
#define BAD_ROM_TEXT "The ROM stopped on an unknown instruction. It is " \
                     "probably not a Tamagotchi P1 ROM."

struct gotchi_settings {
    int sound;   /* 0 off, 1 on */
    int catchup; /* off, 10 minutes, 1, 3 and 8 hours */
};
struct gotchi_settings *gotchi_settings(void);

/* The ROM and the saved pet. false: no ROM. *behind: the seconds the pet has
 * missed and may catch up on. */
bool gotchi_load(uint32_t *behind);
/* After so many seconds without the pet: those it lives through now, as far as
 * the settings let it */
uint32_t gotchi_seconds_behind(uint32_t elapsed);
bool gotchi_ready(void);
/* Time passes at once, in silence. false: the ROM can't run (as with
 * gotchi_run()) */
bool gotchi_skip_ahead(uint32_t seconds);

/* After a pause: time goes on from now. Then run it up to the present. */
void gotchi_resume(void);
bool gotchi_run(void);

const struct tama_screen *gotchi_screen(void);
bool gotchi_changed(void);      /* the screen, since the last call */

void gotchi_press(int button, bool down);   /* 0, 1, 2: A, B, C */
void gotchi_release_all(void);
void gotchi_quiet(void);
void gotchi_new_pet(void);
bool gotchi_save(void);         /* false: it may not be saved */

#endif
