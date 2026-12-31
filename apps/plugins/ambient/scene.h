/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A scene: a moving picture over the whole screen. One shows at a time.
 *
 * tick() moves it on and says with scene_changed() what looks different;
 * draw() draws it as it is and changes nothing, as in every screen of
 * lib/ui. Time is in ticks (HZ a second), so a slow player shows fewer
 * pictures and nothing gets slower. */
#ifndef AMBIENT_SCENE_H
#define AMBIENT_SCENE_H

#include "canvas.h"
#include "few_colors.h"
#include "loudness.h"
#include "motion.h"
#include "plugintexts/ambient.h"

#define MAX_LOOKS 3

struct scene {
    ui_text_id name;
    ui_text_id action;                  /* what a touch does, in a word */
    ui_text_id looks[MAX_LOOKS];
    ui_color swatch[2];                 /* its picture in the list */
    uint8_t frames_per_second;          /* no more than it needs */
    void (*enter)(int look);            /* start anew; few_colors_choose() */
    void (*tick)(int elapsed);
    void (*draw)(void);
    void (*touch)(int x, int y);        /* a tap, or a finger moving */
};

enum scene_id {
    SCENE_EMBERS, SCENE_RAIN, SCENE_STARS, SCENE_AURORA, SCENE_LAVA,
    SCENE_SEA, SCENE_DRIFT, SCENE_CITY, SCENE_FIREWORKS, SCENE_SILK,
    SCENE_COUNT
};
extern const struct scene *const scenes[SCENE_COUNT];
int scene_look_count(const struct scene *scene);

/* A part of the screen has changed (screen_show.c) */
void scene_changed(struct rect r);
static inline void scene_changed_all(void)
{
    scene_changed((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT });
}

/* Sizes are given for a screen 240 pixels wide */
#define SIZED(pixels) ((pixels) * LCD_WIDTH / 240)
/* The same in the 1/16 pixels of ui_circle_sub() and ui_line_sub() */
#define SIZED_SUB(pixels) ((pixels) * 16 * LCD_WIDTH / 240)

/* The scenes' larger arrays. Only one scene shows, so they share their
 * memory: a scene fills its part anew in its enter(). */
#define SCENE_MEMORY 2048
extern union scene_memory {
    uint8_t bytes[SCENE_MEMORY];
    void *for_alignment;
} scene_memory;

/* struct NAME *const NAME, in that memory */
#define SCENE_STATE(name) \
    _Static_assert(sizeof(struct name) <= SCENE_MEMORY, \
                   #name " doesn't fit"); \
    static struct name *const name = (struct name *)scene_memory.bytes

#endif
