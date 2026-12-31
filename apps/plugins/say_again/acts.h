/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the character can do: short movements, each a few poses in a row.
 * They are added to how it stands at the time, so all of them work in every
 * mood, and the springs of pose.h join them up. */
#ifndef SAY_AGAIN_ACTS_H
#define SAY_AGAIN_ACTS_H

#include "pose.h"
#include "noises.h"

enum act {
    ACT_NONE,
    /* by itself */
    ACT_LOOK, ACT_LOOK_UP, ACT_STRETCH, ACT_EAR_FLICK, ACT_TAP_FOOT, ACT_YAWN,
    /* to you */
    ACT_WAVE, ACT_WAKE, ACT_PROUD,
    /* when touched */
    ACT_PETTED, ACT_COO, ACT_SNEEZE,
    ACT_GIGGLE, ACT_LAUGH, ACT_HICCUP,
    ACT_HOP, ACT_KICK, ACT_STOMP,
    ACTS
};

/* `mirrored`: to the other side */
void act_start(enum act act, bool mirrored, long now);
void act_stop(void);
bool act_is_on(void);
/* Add what the act does at this time to the pose. Returns the noise that
 * goes with it, once, when it is due; else NOISE_NONE. */
enum noise act_play(struct pose *pose, long now);

#endif
