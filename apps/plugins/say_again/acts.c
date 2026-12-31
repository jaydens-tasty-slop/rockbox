/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "acts.h"

/* A pose to aim for from a moment on, until the next one's. After the last
 * the act is over, so that one only says how long the one before is held. */
struct key {
    unsigned short milliseconds;
    unsigned char noise;                /* that starts with it */
    struct pose pose;
};

#define POSE(...) .pose = { .at = { __VA_ARGS__ } }
#define END(ms) { .milliseconds = ms }

/* ---- by itself ---- */

static const struct key look[] = {
    {    0, POSE([GAZE] = 80) },
    {  180, POSE([GAZE] = 80, [TURN] = 24, [LEAN] = 2, [EAR_LEFT] = -14) },
    { 1300, POSE([GAZE] = -10, [TURN] = 24) },
    END(1600)
};
static const struct key look_up[] = {
    {    0, POSE([GAZE_UP] = 80, [GAZE] = -30) },
    {  200, POSE([GAZE_UP] = 80, [GAZE] = -30, [NOD] = -9, [TURN] = -8,
                 [MOUTH_OPEN] = 14, [SMILE] = -30) },
    END(1500)
};
static const struct key stretch[] = {
    {    0, POSE([STRETCH] = -9, [LID] = 20) },
    {  350, POSE([STRETCH] = 14, [ARM_LEFT] = 120, [ARM_RIGHT] = 120,
                 [LID] = 96, [EAR_LEFT] = -22, [EAR_RIGHT] = -22,
                 [NOD] = -7) },
    { 1300, POSE([STRETCH] = -5, [LEAN] = 5, [ARM_LEFT] = 20,
                 [ARM_RIGHT] = 20) },
    END(1600)
};
static const struct key ear_flick[] = {
    {   0, POSE([EAR_LEFT] = 42, [GAZE] = -40) },
    { 110, POSE([EAR_LEFT] = -18, [GAZE] = -40) },
    { 240, POSE([EAR_LEFT] = 30) },
    END(350)
};
static const struct key tap_foot[] = {
    {    0, POSE([FOOT_RIGHT] = 34, [GAZE] = 40, [GAZE_UP] = -40) },
    {  170, POSE([GAZE] = 40, [GAZE_UP] = -40) },
    {  340, POSE([FOOT_RIGHT] = 34, [GAZE] = 40, [GAZE_UP] = -40) },
    {  510, POSE([GAZE] = 40, [GAZE_UP] = -40) },
    {  680, POSE([FOOT_RIGHT] = 34, [LEAN] = -3) },
    {  850, POSE([LEAN] = -3) },
    END(1050)
};
static const struct key yawn[] = {
    {    0, NOISE_YAWN, POSE([NOD] = -6, [LID] = 30, [MOUTH_OPEN] = 30,
                 [SMILE] = -60) },
    {  350, POSE([NOD] = -13, [LID] = 98, [MOUTH_OPEN] = 100, [SMILE] = -100,
                 [MOUTH_WIDE] = 10, [STRETCH] = 9, [ARM_LEFT] = 40,
                 [EAR_LEFT] = 30, [EAR_RIGHT] = 30, [EAR_FLARE] = -20) },
    { 1350, POSE([NOD] = 4, [LID] = 70, [MOUTH_OPEN] = 18, [STRETCH] = -5,
                 [EAR_LEFT] = 14, [EAR_RIGHT] = 14) },
    END(1900)
};

/* ---- to you ---- */

static const struct key wave[] = {
    {    0, NOISE_HELLO, POSE([STRETCH] = -8, [LOW_LID] = 10) },
    {  160, POSE([STRETCH] = 7, [ARM_RIGHT] = 125, [LEAN] = -5,
                 [MOUTH_OPEN] = 45, [SMILE] = 40, [BLUSH] = 30) },
    {  420, POSE([ARM_RIGHT] = 85, [LEAN] = -5, [MOUTH_OPEN] = 30,
                 [SMILE] = 40, [BLUSH] = 30) },
    {  640, POSE([ARM_RIGHT] = 125, [LEAN] = -5, [MOUTH_OPEN] = 40,
                 [SMILE] = 40, [BLUSH] = 30) },
    {  860, POSE([ARM_RIGHT] = 85, [LEAN] = -5, [SMILE] = 40) },
    { 1080, POSE([ARM_RIGHT] = 120, [LEAN] = -5, [SMILE] = 40) },
    END(1350)
};
static const struct key wake[] = {
    {   0, NOISE_WAKE, POSE([HOP] = 14, [STRETCH] = 14, [LID] = -40,
                [EAR_LEFT] = -30, [EAR_RIGHT] = -30, [EAR_FLARE] = 25,
                [ARM_LEFT] = 50, [ARM_RIGHT] = 50, [MOUTH_OPEN] = 50,
                [SMILE] = -100, [MOUTH_WIDE] = -40) },
    { 230, POSE([STRETCH] = -12, [EAR_FLARE] = 25, [MOUTH_OPEN] = 30,
                [SMILE] = -100, [MOUTH_WIDE] = -40) },
    { 420, POSE([GAZE] = -70, [TURN] = -14) },
    { 760, POSE([GAZE] = 70, [TURN] = 14) },
    { 1100, POSE([LID] = 90) },
    END(1220)
};
static const struct key proud[] = {
    {    0, POSE([STRETCH] = 6, [LOW_LID] = 60, [SMILE] = 40, [BLUSH] = 40,
                 [NOD] = -4) },
    {  700, POSE([NOD] = 8, [LOW_LID] = 60, [SMILE] = 40) },
    {  900, POSE([LOW_LID] = 30, [SMILE] = 40) },
    END(1100)
};

/* ---- its head is touched, from the left ---- */

static const struct key petted[] = {
    {    0, POSE([NOD] = 6, [LEAN] = -4, [STRETCH] = -6, [EAR_LEFT] = 38,
                 [EAR_RIGHT] = 24, [LOW_LID] = 95, [SMILE] = 40,
                 [BLUSH] = 45) },
    {  600, POSE([LEAN] = 4, [STRETCH] = -3, [EAR_LEFT] = 28,
                 [EAR_RIGHT] = 30, [LOW_LID] = 95, [SMILE] = 40,
                 [BLUSH] = 45) },
    { 1100, POSE([LOW_LID] = 30, [BLUSH] = 45) },
    END(1300)
};
static const struct key coo[] = {
    {    0, NOISE_COO, POSE([NOD] = 9, [LEAN] = -9, [STRETCH] = -7,
                 [EAR_LEFT] = 50, [EAR_RIGHT] = 36, [LOW_LID] = 98,
                 [MOUTH_OPEN] = 16, [MOUTH_WIDE] = -45, [SMILE] = -30,
                 [BLUSH] = 80) },
    {  500, POSE([NOD] = 9, [LEAN] = 8, [STRETCH] = -4, [EAR_LEFT] = 40,
                 [EAR_RIGHT] = 46, [LOW_LID] = 98, [MOUTH_OPEN] = 14,
                 [MOUTH_WIDE] = -45, [SMILE] = -30, [BLUSH] = 80) },
    { 1000, POSE([LEAN] = -5, [LOW_LID] = 95, [SMILE] = 50, [BLUSH] = 80) },
    END(1500)
};
static const struct key sneeze[] = {
    {    0, POSE([NOD] = -6, [LID] = 30, [LOW_LID] = 25, [MOUTH_OPEN] = 20,
                 [SMILE] = -100) },
    {  350, POSE([NOD] = -12, [LID] = 45, [LOW_LID] = 35, [MOUTH_OPEN] = 48,
                 [SMILE] = -100, [STRETCH] = 10, [EAR_LEFT] = -20,
                 [EAR_RIGHT] = -20) },
    {  780, NOISE_SNEEZE, POSE([NOD] = 24, [LID] = 100, [MOUTH_OPEN] = 60,
                 [MOUTH_WIDE] = 30, [STRETCH] = -18, [EAR_LEFT] = 55,
                 [EAR_RIGHT] = 55, [HOP] = 5, [ARM_LEFT] = 30,
                 [ARM_RIGHT] = 30) },
    { 1050, POSE([NOD] = 6, [LID] = 100, [SMILE] = -70) },
    { 1300, POSE([LID] = -20, [SMILE] = -70, [MOUTH_WIDE] = -40) },
    END(1800)
};

/* ---- its belly ---- */

#define TICKLED [LOW_LID] = 98, [SMILE] = 80, [BLUSH] = 50, \
                [MOUTH_WIDE] = 40, \
                [ARM_LEFT_FRONT] = 45, [ARM_RIGHT_FRONT] = 45

static const struct key giggle[] = {
    {   0, NOISE_GIGGLE, POSE(TICKLED, [STRETCH] = -9, [LEAN] = 5,
                [MOUTH_OPEN] = 40) },
    { 140, POSE(TICKLED, [STRETCH] = 4, [LEAN] = 7, [MOUTH_OPEN] = 20) },
    { 280, POSE(TICKLED, [STRETCH] = -8, [LEAN] = 4, [MOUTH_OPEN] = 45) },
    { 420, POSE(TICKLED, [STRETCH] = 3, [LEAN] = 6, [MOUTH_OPEN] = 20) },
    { 560, POSE(TICKLED, [STRETCH] = -6, [LEAN] = 3, [MOUTH_OPEN] = 40) },
    { 760, POSE([LOW_LID] = 40, [SMILE] = 60, [BLUSH] = 50) },
    END(1000)
};
static const struct key laugh[] = {
    {    0, NOISE_LAUGH, POSE(TICKLED, [NOD] = -10, [STRETCH] = 6,
                 [MOUTH_OPEN] = 95, [EAR_LEFT] = 30, [EAR_RIGHT] = 30) },
    {  190, POSE(TICKLED, [NOD] = -4, [STRETCH] = -10, [LEAN] = -8,
                 [MOUTH_OPEN] = 70, [FOOT_LEFT] = 40) },
    {  380, POSE(TICKLED, [NOD] = -10, [STRETCH] = 5, [LEAN] = -4,
                 [MOUTH_OPEN] = 95) },
    {  570, POSE(TICKLED, [NOD] = -4, [STRETCH] = -10, [LEAN] = 8,
                 [MOUTH_OPEN] = 70, [FOOT_RIGHT] = 40) },
    {  760, POSE(TICKLED, [NOD] = -10, [STRETCH] = 5, [LEAN] = 4,
                 [MOUTH_OPEN] = 90) },
    {  950, POSE(TICKLED, [NOD] = 4, [STRETCH] = -9, [LEAN] = -6,
                 [MOUTH_OPEN] = 60, [FOOT_LEFT] = 40) },
    { 1150, POSE(TICKLED, [NOD] = 8, [STRETCH] = -4, [MOUTH_OPEN] = 35) },
    END(1500)
};
static const struct key hiccup[] = {
    {    0, NOISE_HICCUP, POSE([HOP] = 7, [STRETCH] = 8, [LID] = -20,
                 [MOUTH_OPEN] = 35, [MOUTH_WIDE] = -50, [SMILE] = -60,
                 [EAR_LEFT] = -15, [EAR_RIGHT] = -15) },
    {  130, POSE([STRETCH] = -7, [SMILE] = -60) },
    {  300, POSE([GAZE_UP] = -70, [SMILE] = -60, [ARM_LEFT_FRONT] = 50,
                 [ARM_RIGHT_FRONT] = 50) },
    { 1100, NOISE_HICCUP, POSE([HOP] = 9, [STRETCH] = 9, [LID] = -20,
                 [MOUTH_OPEN] = 35, [MOUTH_WIDE] = -50, [SMILE] = -60,
                 [EAR_LEFT] = -15, [EAR_RIGHT] = -15) },
    { 1230, POSE([STRETCH] = -8, [SMILE] = -40) },
    { 1500, POSE([LOW_LID] = 60, [SMILE] = 40, [BLUSH] = 60) },
    END(2000)
};

/* ---- its feet; the left one ---- */

static const struct key hop[] = {
    {   0, POSE([STRETCH] = -15, [GAZE_UP] = -50, [ARM_LEFT] = -10,
                [ARM_RIGHT] = -10) },
    { 150, NOISE_HOP, POSE([HOP] = 19, [STRETCH] = 13, [ARM_LEFT] = 75,
                [ARM_RIGHT] = 75, [MOUTH_OPEN] = 45, [SMILE] = 50) },
    { 330, POSE([HOP] = 15, [STRETCH] = 5, [ARM_LEFT] = 75,
                [ARM_RIGHT] = 75, [MOUTH_OPEN] = 45, [SMILE] = 50) },
    { 430, POSE([STRETCH] = -14, [LOW_LID] = 50, [SMILE] = 40) },
    { 600, POSE([LOW_LID] = 50, [SMILE] = 40) },
    END(800)
};
static const struct key kick[] = {
    {   0, NOISE_KICK, POSE([FOOT_LEFT] = 85, [LEAN] = 9, [GAZE] = -30,
                [GAZE_UP] = -80, [ARM_RIGHT] = 60, [LOW_LID] = 40,
                [MOUTH_OPEN] = 35, [SMILE] = 50) },
    { 170, POSE([FOOT_LEFT] = 35, [LEAN] = 9, [GAZE] = -30, [GAZE_UP] = -80,
                [ARM_RIGHT] = 60, [LOW_LID] = 40, [SMILE] = 50) },
    { 320, POSE([FOOT_LEFT] = 90, [LEAN] = 10, [GAZE] = -30, [GAZE_UP] = -80,
                [ARM_RIGHT] = 70, [LOW_LID] = 40, [MOUTH_OPEN] = 35,
                [SMILE] = 50) },
    { 490, POSE([FOOT_LEFT] = 30, [LEAN] = 7, [ARM_RIGHT] = 50) },
    { 640, POSE([STRETCH] = -5, [SMILE] = 40) },
    END(850)
};
static const struct key stomp[] = {
    {   0, POSE([FOOT_LEFT] = 70, [LEAN] = 8, [LID] = 32, [SMILE] = -70,
                [ARM_LEFT] = 35, [ARM_RIGHT] = 35) },
    { 200, NOISE_STOMP, POSE([STRETCH] = -9, [LID] = 32, [SMILE] = -70,
                [ARM_LEFT] = 35, [ARM_RIGHT] = 35, [EAR_LEFT] = 15,
                [EAR_RIGHT] = 15) },
    { 420, POSE([FOOT_RIGHT] = 70, [LEAN] = -8, [LID] = 32, [SMILE] = -70,
                [ARM_LEFT] = 35, [ARM_RIGHT] = 35) },
    { 620, NOISE_STOMP, POSE([STRETCH] = -9, [LID] = 32, [SMILE] = -70,
                [ARM_LEFT] = 35, [ARM_RIGHT] = 35, [EAR_LEFT] = 15,
                [EAR_RIGHT] = 15) },
    { 900, POSE([TURN] = 18, [NOD] = -4, [LID] = 40, [GAZE] = -90,
                [SMILE] = -40) },
    END(1700)
};

/* ---- the list ---- */

#define KEYS(keys) { keys, ARRAYLEN(keys) }

static const struct { const struct key *keys; int count; } acts[ACTS] = {
    [ACT_LOOK] = KEYS(look), [ACT_LOOK_UP] = KEYS(look_up),
    [ACT_STRETCH] = KEYS(stretch), [ACT_EAR_FLICK] = KEYS(ear_flick),
    [ACT_TAP_FOOT] = KEYS(tap_foot), [ACT_YAWN] = KEYS(yawn),
    [ACT_WAVE] = KEYS(wave), [ACT_WAKE] = KEYS(wake),
    [ACT_PROUD] = KEYS(proud),
    [ACT_PETTED] = KEYS(petted), [ACT_COO] = KEYS(coo),
    [ACT_SNEEZE] = KEYS(sneeze),
    [ACT_GIGGLE] = KEYS(giggle), [ACT_LAUGH] = KEYS(laugh),
    [ACT_HICCUP] = KEYS(hiccup),
    [ACT_HOP] = KEYS(hop), [ACT_KICK] = KEYS(kick), [ACT_STOMP] = KEYS(stomp),
};

/* ---- the one that is on ---- */

static struct {
    enum act act;               /* ACT_NONE: none */
    bool mirrored;
    long start;
    int next_key;               /* whose noise has not been given yet */
} playing;

void act_start(enum act act, bool mirrored, long now)
{
    playing.act = act;
    playing.mirrored = mirrored;
    playing.start = now;
    playing.next_key = 0;
}

void act_stop(void)
{
    playing.act = ACT_NONE;
}

bool act_is_on(void)
{
    return playing.act != ACT_NONE;
}

enum noise act_play(struct pose *pose, long now)
{
    const struct key *keys = acts[playing.act].keys;
    int count = acts[playing.act].count, key = -1;
    int elapsed = (now - playing.start) * (1000 / HZ);
    enum noise noise = NOISE_NONE;

    while (key + 1 < count && keys[key + 1].milliseconds <= elapsed)
        key++;
    for (; playing.next_key <= key; playing.next_key++)
        if (keys[playing.next_key].noise)
            noise = keys[playing.next_key].noise;
    if (key < 0)
        return NOISE_NONE;
    if (key == count - 1) {
        act_stop();
        return noise;
    }

    struct pose change = keys[key].pose;
    if (playing.mirrored)
        change = pose_mirrored(&change);
    pose_add(pose, &change);
    return noise;
}
