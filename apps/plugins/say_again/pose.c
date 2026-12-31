/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pose.h"
#include "lib/ui/ui_numbers.h"

#define STEP_MS     10
#define MAX_STEPS   10          /* after a pause it need not catch up */

/* For each step: how much of the way is added to the speed, and how much of
 * the speed is lost, in 1024ths */
struct spring { short pull, drag; };

static const struct spring
    quick = { 170, 700 },       /* there in a tenth of a second */
    firm = { 34, 270 },         /* a third, and a little past it */
    calm = { 12, 170 },
    floppy = { 20, 85 };        /* swings a few times */

static const struct spring *const springs[JOINTS] = {
    [TURN] = &firm, [LEAN] = &firm, [NOD] = &firm,
    [STRETCH] = &firm, [HOP] = &quick,
    [EAR_LEFT] = &floppy, [EAR_RIGHT] = &floppy,
    [EAR_LEFT_FRONT] = &firm, [EAR_RIGHT_FRONT] = &firm, [EAR_FLARE] = &firm,
    [ARM_LEFT] = &firm, [ARM_RIGHT] = &firm,
    [ARM_LEFT_FRONT] = &firm, [ARM_RIGHT_FRONT] = &firm,
    [FOOT_LEFT] = &firm, [FOOT_RIGHT] = &firm,
    [GAZE] = &quick, [GAZE_UP] = &quick,
    [LID] = &quick, [LOW_LID] = &quick,
    [MOUTH_OPEN] = &quick, [MOUTH_WIDE] = &quick,
    [SMILE] = &firm, [BLUSH] = &calm, [BELLY] = &quick,
};

/* In 1/256ths; the speeds are for each step */
static int position[JOINTS], speed[JOINTS], goal[JOINTS];

/* ---- poses ---- */

static const unsigned char other_side[JOINTS] = {
    [EAR_LEFT] = EAR_RIGHT, [EAR_RIGHT] = EAR_LEFT,
    [EAR_LEFT_FRONT] = EAR_RIGHT_FRONT, [EAR_RIGHT_FRONT] = EAR_LEFT_FRONT,
    [ARM_LEFT] = ARM_RIGHT, [ARM_RIGHT] = ARM_LEFT,
    [ARM_LEFT_FRONT] = ARM_RIGHT_FRONT, [ARM_RIGHT_FRONT] = ARM_LEFT_FRONT,
    [FOOT_LEFT] = FOOT_RIGHT, [FOOT_RIGHT] = FOOT_LEFT,
};

struct pose pose_mirrored(const struct pose *pose)
{
    struct pose mirrored = *pose;

    for (int joint = 0; joint < JOINTS; joint++)
        if (other_side[joint])
            mirrored.at[joint] = pose->at[other_side[joint]];
    mirrored.at[TURN] = -pose->at[TURN];
    mirrored.at[LEAN] = -pose->at[LEAN];
    mirrored.at[GAZE] = -pose->at[GAZE];
    return mirrored;
}

void pose_add_to(struct pose *pose, enum joint joint, int change)
{
    pose->at[joint] = ui_clamp(pose->at[joint] + change, -127, 127);
}

void pose_add(struct pose *pose, const struct pose *change)
{
    for (int joint = 0; joint < JOINTS; joint++)
        pose_add_to(pose, joint, change->at[joint]);
}

/* ---- the springs ---- */

void pose_aim(const struct pose *aim)
{
    for (int joint = 0; joint < JOINTS; joint++)
        goal[joint] = aim->at[joint] * 256;
}

/* The ears are left behind by what the body does */
static void swing_ears(void)
{
    int fall = speed[HOP] + speed[STRETCH] * 2, sideways = speed[LEAN];

    speed[EAR_LEFT] += (fall - sideways) / 12;
    speed[EAR_RIGHT] += (fall + sideways) / 12;
}

static void step(void)
{
    for (int joint = 0; joint < JOINTS; joint++) {
        const struct spring *spring = springs[joint];

        speed[joint] += ((goal[joint] - position[joint]) * spring->pull -
                         speed[joint] * spring->drag) / 1024;
        position[joint] += speed[joint];
    }
    swing_ears();
}

void pose_advance(int milliseconds)
{
    static int left_over;

    left_over = MIN(left_over + milliseconds, MAX_STEPS * STEP_MS);
    for (; left_over >= STEP_MS; left_over -= STEP_MS)
        step();
}

int pose_joint(enum joint joint)
{
    return position[joint];
}
