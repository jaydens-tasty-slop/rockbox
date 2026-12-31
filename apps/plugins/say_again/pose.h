/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How the character holds itself. A pose is a value for each joint; whatever
 * wants to move it says which pose to aim for, and every joint goes there as
 * if on a spring. So any movement runs into the next, nothing jumps, and the
 * ears swing on after the head has stopped. */
#ifndef SAY_AGAIN_POSE_H
#define SAY_AGAIN_POSE_H

#include "plugin.h"

/* Left and right are the viewer's. Angles are in degrees, the rest in
 * percent. */
enum joint {
    TURN,                       /* about its axis; more: to the right */
    LEAN,                       /* more: to the right */
    NOD,                        /* more: towards the viewer */
    STRETCH,                    /* taller and thinner, or squashed */
    HOP,                        /* off the ground, of its height */
    EAR_LEFT, EAR_RIGHT,        /* 0: straight up, 90: out to the side */
    EAR_LEFT_FRONT, EAR_RIGHT_FRONT,    /* its opening to the viewer */
    EAR_FLARE,                  /* the openings: wider, or closed */
    ARM_LEFT, ARM_RIGHT,        /* 0: hangs down, 90: out to the side */
    ARM_LEFT_FRONT, ARM_RIGHT_FRONT,
    FOOT_LEFT, FOOT_RIGHT,      /* lifted */
    GAZE, GAZE_UP,              /* -100 .. 100; more: right, up */
    LID,                        /* closed from above */
    LOW_LID,                    /* and from below, as when smiling */
    MOUTH_OPEN,
    MOUTH_WIDE,                 /* wider or narrower */
    SMILE,                      /* less than 0: the corners hang */
    BLUSH,
    BELLY,                      /* its loudspeaker: pushed out */
    JOINTS
};

struct pose { signed char at[JOINTS]; };

/* The same seen in a mirror */
struct pose pose_mirrored(const struct pose *pose);
/* Add to a pose; a joint stays within what its type can hold */
void pose_add(struct pose *pose, const struct pose *change);
void pose_add_to(struct pose *pose, enum joint joint, int change);

/* Go there from now on */
void pose_aim(const struct pose *aim);
void pose_advance(int milliseconds);
/* Where a joint is, in 1/256ths */
int pose_joint(enum joint joint);

#endif
