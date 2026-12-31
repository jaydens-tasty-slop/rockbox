/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the user chose, kept in a file from one visit to the next. */
#ifndef AMBIENT_STATE_H
#define AMBIENT_STATE_H

#include "light.h"
#include "scene.h"

/* What is on the screen: a light, or VIEW_SCENES + a scene */
enum { VIEW_LAMP = LIGHT_LAMP, VIEW_SCENES = LIGHT_COUNT,
       VIEW_COUNT = VIEW_SCENES + SCENE_COUNT };

enum { STRENGTH_FULL, STRENGTH_SOFT, STRENGTH_PALE, STRENGTH_COUNT };
enum { OPENS_LAMP, OPENS_LAST_VIEW };
enum { SLEEP_SCREEN_OFF, SLEEP_PLAYER_OFF };

/* The layout is the file's: a change needs a new STATE_VERSION */
struct lamp_state {
    uint32_t version;
    uint8_t view;
    struct { uint8_t place, brightness; } light[LIGHT_COUNT];
    uint8_t scene_brightness;
    uint8_t look[SCENE_COUNT];
    uint8_t opens;
    uint8_t color_strength;
    uint8_t signal_pattern;
    uint8_t shows_clock;
    uint8_t follows_music;
    uint8_t sleep_minutes;              /* the last choice */
    uint8_t sleep_action;
    uint8_t is_dithered;                /* was unused: 0 in old files */
};
_Static_assert(sizeof(struct lamp_state) == 32, "old files have 32 bytes");
extern struct lamp_state state;

void state_load(void);
void state_save(void);

#endif
