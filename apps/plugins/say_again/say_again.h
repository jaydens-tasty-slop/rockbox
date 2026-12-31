/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Say Again: what its screen and its menu share. */
#ifndef SAY_AGAIN_H
#define SAY_AGAIN_H

#include "lib/ui/ui.h"
#include "lang.h"
#include "talk.h"
#include "plugintexts/say_again.h"

extern const struct ui_screen play_screen, ask_screen;

/* Let it listen; asks first if that is new or stops the music */
void app_listen(void);
void app_start_listening(void);            /* the answer was yes */
void app_be_quiet(void);
bool app_is_listening(void);
/* A text for each voice */
extern const ui_text_id voice_names[VOICES];
/* Use this voice from now on, and say the last phrase in it */
void app_set_voice(enum voice voice);
void app_keep_phrase(void);
void app_open_menu(void);
/* Many times a second */
void app_tick(void);

/* What stands around the character (stage.c) */
enum stage_part { STAGE_WALL, STAGE_RIM, STAGE_FLOOR };
ui_color stage_color(enum stage_part part);
void stage_draw(struct rect stage);
void stage_draw_effects(void);
struct rect stage_effects_bounds(void);
void stage_set_effects(bool asleep, bool dancing);
/* Put the camera where the character fits into the stage */
void stage_set_camera(struct rect stage);

#endif
