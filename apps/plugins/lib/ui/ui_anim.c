/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_anim.h"

/* Progress through an animation, 0..ONE */
#define ONE 1024

static int ease(int progress, enum ui_easing easing)
{
    int left = ONE - progress;

    switch (easing) {
    case UI_EASE_OUT:           /* cubic */
        return ONE - left * left / ONE * left / ONE;
    case UI_EASE_IN_OUT:        /* 3p^2 - 2p^3 */
        return progress * progress / ONE * (3 * ONE - 2 * progress) / ONE;
    case UI_EASE_BOUNCE: {      /* past the end by a tenth, then back */
        int beyond = left * progress / ONE * progress / ONE * 4 / 5;
        return ONE - left * left / ONE * left / ONE + beyond;
    }
    default:
        return progress;
    }
}

void ui_anim_start(struct ui_anim *anim, int from, int to, int duration,
                   enum ui_easing easing)
{
    *anim = (struct ui_anim){
        .from = from, .to = to, .duration = duration, .easing = easing,
        .start_tick = *rb->current_tick,
    };
}

void ui_anim_retarget(struct ui_anim *anim, int to, int duration)
{
    ui_anim_start(anim, ui_anim_value(anim), to, duration, UI_EASE_OUT);
}

bool ui_anim_running(const struct ui_anim *anim)
{
    /* without a duration it is at its end, also when it began after the
     * frame's time (see ui_anim_value) */
    return anim->duration > 0 && ui_now() - anim->start_tick < anim->duration;
}

int ui_anim_value(const struct ui_anim *anim)
{
    if (!ui_anim_running(anim))
        return anim->to;

    /* a frame's time may be just before an animation begun while drawing */
    int elapsed = MAX(ui_now() - anim->start_tick, 0);
    int progress = ease(elapsed * ONE / anim->duration, anim->easing);
    return anim->from +
           (int)((long long)(anim->to - anim->from) * progress / ONE);
}
