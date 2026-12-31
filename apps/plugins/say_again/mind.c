/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "mind.h"
#include "space.h"

/* After so long without anything happening */
#define BORED_AFTER     (35 * HZ)
#define ASLEEP_AFTER    (70 * HZ)

#define BLINK_LENGTH    (HZ / 10)
#define LOOK_LENGTH     (2 * HZ)
#define SNORE_PAUSE     (10 * HZ)
/* Touched again within this time, it does the next thing */
#define TOUCH_MEMORY    (5 * HZ)
#define MAX_REACTIONS   3

static enum attention attention;
static long last_event;                 /* something happened to it */
static bool was_asleep;
static long next_idle, next_blink, next_glance, next_snore;
static struct { int right, up; long until; } looking;
static struct { long start; bool to_right; } beat;
static struct { enum obbo_part part; int times; long last; } touched;

/* ---- how it stands ---- */

static const struct pose stands[] = {
    [ATTENTION_FREE] = { .at = {
        [EAR_LEFT] = 32, [EAR_RIGHT] = 32, [EAR_LEFT_FRONT] = 42,
        [EAR_RIGHT_FRONT] = 42, [ARM_LEFT] = 24, [ARM_RIGHT] = 24,
        [LID] = 6, [SMILE] = 60, [BLUSH] = 14 } },
    [ATTENTION_WAITING] = { .at = {
        [EAR_LEFT] = 36, [EAR_RIGHT] = 36, [EAR_LEFT_FRONT] = 52,
        [EAR_RIGHT_FRONT] = 52, [EAR_FLARE] = 8, [ARM_LEFT] = 22,
        [ARM_RIGHT] = 22, [NOD] = 3, [SMILE] = 70, [BLUSH] = 14 } },
    [ATTENTION_HEARING] = { .at = {
        [EAR_LEFT] = 40, [EAR_RIGHT] = 56, [EAR_LEFT_FRONT] = 58,
        [EAR_RIGHT_FRONT] = 50, [EAR_FLARE] = 12, [ARM_LEFT] = 14,
        [ARM_RIGHT] = 14, [NOD] = 9, [LEAN] = 7, [STRETCH] = 4,
        [LID] = -20, [SMILE] = 20, [MOUTH_WIDE] = -45, [BLUSH] = 14 } },
    [ATTENTION_SPEAKING] = { .at = {
        [EAR_LEFT] = 42, [EAR_RIGHT] = 42, [EAR_LEFT_FRONT] = 34,
        [EAR_RIGHT_FRONT] = 34, [ARM_LEFT] = 40, [ARM_RIGHT] = 40,
        [ARM_LEFT_FRONT] = 20, [ARM_RIGHT_FRONT] = 20, [NOD] = -3,
        [SMILE] = 60, [BLUSH] = 24 } },
    [ATTENTION_DANCING] = { .at = {
        [EAR_LEFT] = 36, [EAR_RIGHT] = 36, [EAR_LEFT_FRONT] = 40,
        [EAR_RIGHT_FRONT] = 40, [ARM_LEFT] = 55, [ARM_RIGHT] = 55,
        [LOW_LID] = 14, [SMILE] = 90, [MOUTH_OPEN] = 26,
        [MOUTH_WIDE] = 30, [BLUSH] = 40 } },
};
static const struct pose bored = { .at = {
    [EAR_LEFT] = 38, [EAR_RIGHT] = 44, [EAR_FLARE] = -8, [LID] = 32,
    [STRETCH] = -5, [SMILE] = -75, [ARM_LEFT] = -12, [ARM_RIGHT] = -12 } };
static const struct pose asleep = { .at = {
    [EAR_LEFT] = 98, [EAR_RIGHT] = 104, [EAR_LEFT_FRONT] = 34,
    [EAR_RIGHT_FRONT] = 34, [EAR_FLARE] = -26, [ARM_LEFT] = 10,
    [ARM_RIGHT] = 10, [LID] = 100, [STRETCH] = -11, [NOD] = 9, [LEAN] = 4,
    [SMILE] = 25, [BLUSH] = 22 } };

/* ---- the mood ---- */

enum mood mind_mood(long now)
{
    long quiet_for = now - last_event;

    if (attention > ATTENTION_WAITING || quiet_for < BORED_AFTER)
        return MOOD_AWAKE;
    return quiet_for < ASLEEP_AFTER ? MOOD_BORED : MOOD_ASLEEP;
}

/* Something happened: it is wide awake */
static void rouse(long now)
{
    if (mind_mood(now) == MOOD_ASLEEP)
        act_start(ACT_WAKE, false, now);
    last_event = now;
    next_idle = now + 3 * HZ;
}

void mind_start(long now)
{
    attention = ATTENTION_FREE;
    last_event = now;
    was_asleep = false;
    touched.times = 0;
    next_idle = now + 4 * HZ;
    next_blink = now + 2 * HZ;
    next_glance = now;
}

void mind_attend(enum attention new_attention, long now)
{
    if (new_attention == attention)
        return;
    if (new_attention != ATTENTION_FREE && new_attention != ATTENTION_WAITING)
        rouse(now);
    if (attention > ATTENTION_WAITING)          /* what it did is over now */
        last_event = now;
    attention = new_attention;
}

/* ---- what is done to it ---- */

static const enum act reactions[OBBO_PARTS][MAX_REACTIONS] = {
    [OBBO_HEAD] = { ACT_PETTED, ACT_COO, ACT_SNEEZE },
    [OBBO_BELLY] = { ACT_GIGGLE, ACT_LAUGH, ACT_HICCUP },
    [OBBO_FEET] = { ACT_HOP, ACT_KICK, ACT_STOMP },
};

void mind_do(enum act act, long now)
{
    rouse(now);
    act_start(act, false, now);
}

void mind_touch(enum obbo_part part, bool right_half, long now)
{
    bool sleeping = mind_mood(now) == MOOD_ASLEEP;
    bool again = part == touched.part && touched.times > 0 &&
                 now - touched.last < TOUCH_MEMORY;

    rouse(now);
    if (part == OBBO_NOTHING || sleeping)       /* waking up is enough */
        return;
    touched.times = again ? touched.times % MAX_REACTIONS + 1 : 1;
    touched.part = part;
    touched.last = now;
    act_start(reactions[part][touched.times - 1], right_half, now);
}

void mind_look_at(int right, int up, long now)
{
    if (mind_mood(now) == MOOD_ASLEEP)
        return;
    looking.right = right;
    looking.up = up;
    looking.until = now + LOOK_LENGTH;
}

void mind_beat(long now)
{
    beat.start = now;
    beat.to_right = !beat.to_right;
}

/* ---- what it does by itself ---- */

static int random_ticks(int least, int most)
{
    return least + rb->rand() % (most - least);
}

static enum act idle_act(enum mood mood)
{
    static const enum act
        when_awake[] = { ACT_LOOK, ACT_LOOK_UP, ACT_EAR_FLICK, ACT_STRETCH,
                         ACT_LOOK, ACT_TAP_FOOT },
        when_bored[] = { ACT_YAWN, ACT_LOOK, ACT_TAP_FOOT, ACT_YAWN },
        when_waiting[] = { ACT_EAR_FLICK, ACT_LOOK };

    if (mood == MOOD_BORED)
        return when_bored[rb->rand() % ARRAYLEN(when_bored)];
    if (attention == ATTENTION_WAITING)
        return when_waiting[rb->rand() % ARRAYLEN(when_waiting)];
    return when_awake[rb->rand() % ARRAYLEN(when_awake)];
}

static void do_idle_things(enum mood mood, long now)
{
    if (attention > ATTENTION_WAITING || mood == MOOD_ASLEEP || act_is_on() ||
        TIME_BEFORE(now, next_idle))
        return;
    act_start(idle_act(mood), rb->rand() & 1, now);
    next_idle = now + random_ticks(5 * HZ, 10 * HZ);
}

static void glance_about(struct pose *pose, long now)
{
    static int right, up;

    if (TIME_BEFORE(now, looking.until)) {
        pose_add_to(pose, GAZE, looking.right);
        pose_add_to(pose, GAZE_UP, looking.up);
        pose_add_to(pose, TURN, looking.right / 5);
        return;
    }
    if (!TIME_BEFORE(now, next_glance)) {
        right = rb->rand() % 60 - 30;
        up = rb->rand() % 40 - 15;
        next_glance = now + random_ticks(HZ, 4 * HZ);
    }
    pose_add_to(pose, GAZE, right);
    pose_add_to(pose, GAZE_UP, up);
}

static void blink(struct pose *pose, long now)
{
    if (TIME_BEFORE(now, next_blink))
        return;
    pose_add_to(pose, LID, 100);
    if (!TIME_BEFORE(now, next_blink + BLINK_LENGTH))
        next_blink = now + random_ticks(3 * HZ / 2, 6 * HZ);
}

static void breathe(struct pose *pose, bool sleeping, long now)
{
    int period = sleeping ? 5 * HZ : 7 * HZ / 2;
    int depth = sleeping ? 5 : 2;
    int breath = sine(DEGREES(360) * (now % period) / period);

    pose_add_to(pose, STRETCH, depth * breath / UNIT_LENGTH);
    pose_add_to(pose, ARM_LEFT, 2 * depth * breath / UNIT_LENGTH);
    pose_add_to(pose, ARM_RIGHT, 2 * depth * breath / UNIT_LENGTH);
}

/* The mouth follows the sound, and the rest of it goes along a little */
static void speak(struct pose *pose, int loudness)
{
    pose_add_to(pose, MOUTH_OPEN, loudness);
    pose_add_to(pose, BELLY, loudness / 6);
    pose_add_to(pose, NOD, -loudness / 14);
    pose_add_to(pose, STRETCH, loudness / 16);
    pose_add_to(pose, ARM_LEFT, loudness / 5);
    pose_add_to(pose, ARM_RIGHT, loudness / 3);
}

/* Its ears open to what they hear */
static void hear(struct pose *pose, int loudness)
{
    pose_add_to(pose, EAR_FLARE, loudness / 4);
    pose_add_to(pose, NOD, loudness / 20);
}

/* From one foot to the other: down on the beat, up between two */
static void dance(struct pose *pose, long now)
{
    static const struct pose
        on_beat = { .at = {
            [LEAN] = 8, [STRETCH] = -9, [TURN] = 9, [ARM_RIGHT] = 40,
            [ARM_LEFT] = -25, [FOOT_LEFT] = 16 } },
        after_beat = { .at = {
            [LEAN] = 5, [STRETCH] = 6, [TURN] = 5, [HOP] = 3,
            [ARM_RIGHT] = 25, [ARM_LEFT] = -10, [NOD] = 4 } };
    struct pose step = now - beat.start < HZ / 6 ? on_beat : after_beat;

    if (!beat.to_right)
        step = pose_mirrored(&step);
    pose_add(pose, &step);
}

static enum noise snore(long now)
{
    if (TIME_BEFORE(now, next_snore))
        return NOISE_NONE;
    next_snore = now + SNORE_PAUSE;
    return NOISE_SNORE;
}

/* ---- */

enum noise mind_tick(int loudness, long now)
{
    enum mood mood = mind_mood(now);
    bool sleeping = mood == MOOD_ASLEEP;
    struct pose pose = sleeping ? asleep : stands[attention];
    enum noise noise = NOISE_NONE;

    if (sleeping && !was_asleep) {
        act_stop();
        next_snore = now + 4 * HZ;
    }
    was_asleep = sleeping;
    if (mood == MOOD_BORED)
        pose_add(&pose, &bored);
    breathe(&pose, sleeping, now);
    if (sleeping)
        noise = snore(now);
    else {
        do_idle_things(mood, now);
        glance_about(&pose, now);
        blink(&pose, now);
        noise = act_play(&pose, now);
    }
    if (attention == ATTENTION_DANCING)
        dance(&pose, now);
    if (attention == ATTENTION_HEARING)
        hear(&pose, loudness);
    else if (attention == ATTENTION_SPEAKING)
        speak(&pose, loudness);
    pose_aim(&pose);
    return noise;
}
