/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * RockTrack: instruments: their values by field, and making, copying and
 * deleting them.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "rt.h"

struct instr *instr_current(void)
{
    return app.cur_ins >= 1 ? song.ins[app.cur_ins - 1] : NULL;
}

bool sound_synth(const struct instr *in, struct synth *s)
{
    if (in && in->nsmp && synth_parse(in->smp[0].name, s))
        return true;
    s->src = SRC_SAMPLE;
    s->a = s->b = 0;
    return false;
}

static bool sound_adsr(const struct instr *in, struct adsr *a)
{
    if (in && env_to_adsr(&in->venv, a))
        return true;
    a->a = a->d = 0;
    a->s = 15;
    a->r = 1;
    return false;
}

/* A drawn wave's steps in undo entries: 16 bits hold four of them */
static int pack_steps(const uint8_t steps[4])
{
    return steps[0] | steps[1] << 4 | steps[2] << 8 | steps[3] << 12;
}

static void set_packed_steps(struct instr *in, int first, int packed)
{
    uint8_t steps[WAVE_STEPS];
    synth_wave_get(&in->smp[0], steps);
    for (int i = 0; i < 4; i++)
        steps[first + i] = packed >> i * 4 & 15;
    eng_lock();
    synth_wave_set(in, steps);
    eng_unlock();
}

int instr_param_get(int ins, int param)
{
    const struct instr *in = ins >= 1 ? song.ins[ins - 1] : NULL;
    if (!in)
        return 0;
    const struct sample *sm = in->nsmp ? &in->smp[0] : NULL;
    struct synth s;
    struct adsr a;
    switch (param) {
    case P_SYNTH:
        sound_synth(in, &s);
        return s.src | s.a << 4 | s.b << 9;
    case P_ATK: sound_adsr(in, &a); return a.a;
    case P_DEC: sound_adsr(in, &a); return a.d;
    case P_SUS: sound_adsr(in, &a); return a.s;
    case P_REL: sound_adsr(in, &a); return a.r;
    case P_VOL: return sm ? sm->vol : 0;
    case P_PAN: return sm ? sm->pan : 128;
    case P_TRN: return sm ? sm->rel : 0;
    case P_FINE: return sm ? sm->fine : 0;
    case P_VDEPTH: return in->vdepth;
    case P_VRATE: return in->vrate;
    case P_VSWEEP: return in->vsweep;
    }
    if (param >= P_WAVE && sm) {
        uint8_t steps[WAVE_STEPS];
        synth_wave_get(sm, steps);
        return pack_steps(&steps[(param - P_WAVE) * 4]);
    }
    return 0;
}

void instr_param_set(int ins, int param, int v)
{
    struct instr *in = ins >= 1 ? song.ins[ins - 1] : NULL;
    if (!in)
        return;
    struct sample *sm = in->nsmp ? &in->smp[0] : NULL;
    struct adsr a;
    switch (param) {
    case P_SYNTH: {
        struct synth s = { v & 15, (v >> 4) & 31, (v >> 9) & 15 };
        if (s.src != SRC_SAMPLE && !synth_render(in, &s))
            app_message(ui_tr(ROCKTRACK_NO_MEMORY));
        break;
    }
    case P_ATK: case P_DEC: case P_SUS: case P_REL:
        sound_adsr(in, &a);
        if (param == P_ATK) a.a = v;
        if (param == P_DEC) a.d = v;
        if (param == P_SUS) a.s = v;
        if (param == P_REL) a.r = v;
        eng_lock();
        adsr_to_env(&a, &in->venv);
        eng_unlock();
        break;
    case P_VOL: if (sm) sm->vol = v; break;
    case P_PAN: if (sm) sm->pan = v; break;
    case P_TRN: if (sm) sm->rel = v; break;
    case P_FINE: if (sm) sm->fine = v; break;
    case P_VDEPTH: in->vdepth = v; break;
    case P_VRATE: in->vrate = v; break;
    case P_VSWEEP: in->vsweep = v; break;
    }
    if (param >= P_WAVE && sm)
        set_packed_steps(in, (param - P_WAVE) * 4, v);
}

static void sound_set_param(int param, int v)
{
    int old = instr_param_get(app.cur_ins, param);
    if (old == v)
        return;
    undo_iparam(app.cur_ins, param, old, v);
    instr_param_set(app.cur_ins, param, v);
    app_changed();
}

void sound_draw_wave(const uint8_t steps[WAVE_STEPS])
{
    for (int param = P_WAVE; param < P_COUNT; param++)
        sound_set_param(param, pack_steps(&steps[(param - P_WAVE) * 4]));
}

/* Another source draws over the wave: undoing that brings the steps back,
 * after the source */
static void keep_drawn_wave(void)
{
    for (int param = P_WAVE; param < P_COUNT; param++) {
        int packed = instr_param_get(app.cur_ins, param);
        undo_iparam(app.cur_ins, param, packed, packed);
    }
}

/* ---- fields as numbers ---- */

static int synth_param(const struct synth *s)
{
    return s->src | s->a << 4 | s->b << 9;
}

/* false: the field means nothing to this sound, or is not a number */
bool sound_field_value(int f, int *value, int *min, int *max)
{
    static const struct { int16_t min, max; } plain[I_COUNT] = {
        [I_ATK] = { 0, 15 }, [I_DEC] = { 0, 15 },
        [I_SUS] = { 0, 15 }, [I_REL] = { 1, 15 },
        [I_VOL] = { 0, 64 }, [I_PAN] = { 0, 255 },
        [I_TRN] = { -96, 95 }, [I_FINE] = { -128, 127 },
        [I_VDEPTH] = { 0, 15 }, [I_VRATE] = { 0, 63 },
        [I_VSWEEP] = { 0, 255 },
    };
    struct synth s;
    sound_synth(instr_current(), &s);
    switch (f) {
    case I_TITLE:
    case I_SRC:
        return false;
    case I_SHAPE:
        *min = s.src == SRC_PULSE;
        *max = s.src == SRC_PULSE ? 15 : s.src == SRC_NOISE ? 1 : 24;
        *value = s.a;
        return s.src == SRC_PULSE || s.src == SRC_NOISE ||
               synth_is_drum(s.src);
    case I_LEN:
        *min = 0;
        *max = 15;
        *value = s.b;
        return synth_is_drum(s.src);
    default:
        *min = plain[f].min;
        *max = plain[f].max;
        *value = instr_param_get(app.cur_ins, P_ATK + f - I_ATK);
        return instr_current() != NULL;
    }
}

void sound_field_set(int f, int value)
{
    struct synth s;
    sound_synth(instr_current(), &s);
    switch (f) {
    case I_SHAPE:
        s.a = value;
        sound_set_param(P_SYNTH, synth_param(&s));
        break;
    case I_LEN:
        s.b = value;
        sound_set_param(P_SYNTH, synth_param(&s));
        break;
    default:
        sound_set_param(P_ATK + f - I_ATK, value);
        break;
    }
}

/* One sentence on two lines, with a '|' between them */
static bool may_replace_sample(void)
{
    char question[128];
    char *second;

    rb->strlcpy(question, ui_tr(ROCKTRACK_ASK_REPLACE_SAMPLE),
                sizeof(question));
    second = rb->strchr(question, '|');
    if (second)
        *second++ = '\0';
    return app_confirm(question, second);
}

void sound_set_source(int src)
{
    struct instr *in = instr_current();
    struct synth s;
    if (!sound_synth(in, &s) && in->nsmp && in->smp[0].len &&
        !may_replace_sample())
        return;
    if (s.src == SRC_WAVE && src != SRC_WAVE)
        keep_drawn_wave();
    s.src = src;
    synth_defaults(src, &s.a, &s.b);
    sound_set_param(P_SYNTH, synth_param(&s));
}

void sound_audition(void)
{
    int note = app.pen_note >= 1 && app.pen_note <= 96 ? app.pen_note : 49;
    if (instr_current())
        app_preview(app.cur_ins, note);
}

/* ---- text for fields ---- */

const char *const sound_source_labels[SRC_COUNT] = {
    "SAMPLE", "PULSE", "TRIANGLE", "SAW", "SINE", "NOISE", "WAVE",
    "KICK", "SNARE", "HAT", "TOM",
};

void sound_field_text(int f, char *label, char *value, size_t len)
{
    const struct instr *in = instr_current();
    struct synth s;
    struct adsr a;
    bool syn = sound_synth(in, &s);
    bool adsr = sound_adsr(in, &a);
    const struct sample *sm = in && in->nsmp ? &in->smp[0] : NULL;
    *value = 0;
    switch (f) {
    case I_SRC:
        rb->strcpy(label, "WAVE");
        rb->strlcpy(value, sound_source_labels[s.src], len);
        break;
    case I_SHAPE:
        if (s.src == SRC_PULSE) {
            rb->strcpy(label, "DUTY");
            rb->snprintf(value, len, "%d%%", s.a * 100 / 16);
        } else if (s.src == SRC_NOISE) {
            rb->strcpy(label, "MODE");
            rb->strlcpy(value, s.a ? "METAL" : "WHITE", len);
        } else if (synth_is_drum(s.src)) {
            rb->strcpy(label, "TUNE");
            rb->snprintf(value, len, "%+d", s.a - 12);
        } else if (s.src == SRC_WAVE) {
            rb->strcpy(label, "DRAW");
            rb->strlcpy(value, "\x0b EDIT", len);
        } else if (!syn && sm) {
            rb->strcpy(label, "LEN");
            rb->snprintf(value, len, "%lu", (unsigned long)sm->len);
        } else {
            rb->strcpy(label, "SHAPE");
            rb->strlcpy(value, "-", len);
        }
        break;
    case I_LEN:
        rb->strcpy(label, "LEN");
        if (synth_is_drum(s.src))
            rb->snprintf(value, len, "%d", s.b);
        else
            rb->strlcpy(value, "-", len);
        break;
    case I_ATK: case I_DEC: case I_SUS: case I_REL: {
        static const char *const l[4] = { "ATK", "DEC", "SUS", "REL" };
        int v[4] = { a.a, a.d, a.s, a.r };
        rb->strcpy(label, l[f - I_ATK]);
        if (adsr)
            rb->snprintf(value, len, "%d", v[f - I_ATK]);
        else
            rb->strlcpy(value, "CUSTOM", len);
        break;
    }
    case I_VOL:
        rb->strcpy(label, "VOL");
        rb->snprintf(value, len, "%d", sm ? sm->vol : 0);
        break;
    case I_PAN: {
        int p = sm ? sm->pan : 128;
        rb->strcpy(label, "PAN");
        if (p == 128)
            rb->strlcpy(value, "C", len);
        else
            rb->snprintf(value, len, "%c%d", p < 128 ? 'L' : 'R',
                         ABS(p - 128));
        break;
    }
    case I_TRN:
        rb->strcpy(label, "TRANSP");
        rb->snprintf(value, len, "%+d", sm ? sm->rel - (syn ? 12 : 0) : 0);
        break;
    case I_FINE:
        rb->strcpy(label, "FINE");
        rb->snprintf(value, len, "%+d", sm ? sm->fine : 0);
        break;
    case I_VDEPTH:
        rb->strcpy(label, "VIB");
        if (in && in->vdepth)
            rb->snprintf(value, len, "%d", in->vdepth);
        else
            rb->strlcpy(value, "OFF", len);
        break;
    case I_VRATE:
        rb->strcpy(label, "RATE");
        rb->snprintf(value, len, "%d", in ? in->vrate : 0);
        break;
    case I_VSWEEP:
        rb->strcpy(label, "DELAY");
        rb->snprintf(value, len, "%d", in ? in->vsweep : 0);
        break;
    }
}

#ifdef HAVE_TOUCHSCREEN
#define SOURCE_HELP ui_tr(ROCKTRACK_SOUND_SOURCE)
#define DRAW_HELP   ui_tr(ROCKTRACK_SOUND_DRAWN)
#else
#define SOURCE_HELP "Sound source; \x0b plays it"
#define DRAW_HELP   "\x0b draws the wave, 32 steps"
#endif

const char *sound_field_help(int f)
{
    struct synth s;
    sound_synth(instr_current(), &s);
    switch (f) {
    case I_TITLE: return "\x0b rename, \x0b+\x06\x07 other instrument";
    case I_SRC: return SOURCE_HELP;
    case I_SHAPE:
        if (s.src == SRC_PULSE) return ui_tr(ROCKTRACK_SOUND_DUTY);
        if (s.src == SRC_NOISE) return ui_tr(ROCKTRACK_SOUND_NOISE);
        if (s.src == SRC_WAVE) return DRAW_HELP;
        if (synth_is_drum(s.src)) return ui_tr(ROCKTRACK_SOUND_DRUM_PITCH);
        return ui_tr(ROCKTRACK_SOUND_NO_SHAPE);
    case I_LEN: return ui_tr(ROCKTRACK_SOUND_DRUM_LENGTH);
    case I_ATK: return ui_tr(ROCKTRACK_SOUND_ATTACK);
    case I_DEC: return ui_tr(ROCKTRACK_SOUND_DECAY);
    case I_SUS: return ui_tr(ROCKTRACK_SOUND_SUSTAIN);
    case I_REL: return ui_tr(ROCKTRACK_SOUND_RELEASE);
    case I_VOL: return ui_tr(ROCKTRACK_SOUND_VOLUME);
    case I_PAN: return ui_tr(ROCKTRACK_SOUND_PAN);
    case I_TRN: return ui_tr(ROCKTRACK_SOUND_TRANSPOSE);
    case I_FINE: return ui_tr(ROCKTRACK_SOUND_FINE);
    case I_VDEPTH: return ui_tr(ROCKTRACK_SOUND_VIBRATO_DEPTH);
    case I_VRATE: return ui_tr(ROCKTRACK_SOUND_VIBRATO_SPEED);
    case I_VSWEEP: return ui_tr(ROCKTRACK_SOUND_VIBRATO_DELAY);
    }
    return "";
}

void instr_rename(void)
{
    struct instr *in = instr_current();
    char name[sizeof(in->name)];
    if (!in)
        return;
    rb->strlcpy(name, in->name, sizeof(name));
    if (!rb->kbd_input(name, sizeof(name), NULL)) {
        rb->strlcpy(in->name, name, sizeof(in->name));
        app_changed();
    }
}

void instr_op(int op)
{
    int idx = -1;
    switch (op) {
    case 0:                                     /* new */
    case 1:                                     /* copy */
        for (int i = 0; i < MAX_INS; i++)
            if (!song.ins[i]) {
                idx = i;
                break;
            }
        if (idx < 0) {
            app_message(ui_tr(ROCKTRACK_NO_FREE_INSTRUMENT));
            return;
        }
        if (op == 0) {
            char name[23];
            rb->snprintf(name, sizeof(name), "Instrument %d", idx + 1);
            if (!instr_new_synth(idx, name, SRC_PULSE, 8, 0, 0, 6, 10, 3))
                app_message(ui_tr(ROCKTRACK_NO_MEMORY));
        } else {
            const struct instr *src = instr_current();
            if (!src || !instr_set_samples(idx, src->nsmp)) {
                app_message(ui_tr(src ? ROCKTRACK_NO_MEMORY
                                      : ROCKTRACK_NOTHING_TO_COPY));
                return;
            }
            struct instr *dst = song.ins[idx];
            rb->memcpy(dst, src, sizeof(*dst));
            for (int s = 0; s < src->nsmp; s++) {
                dst->smp[s] = src->smp[s];
                dst->smp[s].data = NULL;
                const struct sample *ss = &src->smp[s];
                struct sample tmp = *ss;
                if (!sample_set_data(&dst->smp[s], ss->len, ss->bits16)) {
                    app_message(ui_tr(ROCKTRACK_NO_MEMORY));
                    return;
                }
                rb->memcpy(dst->smp[s].data, ss->data, ss->len << ss->bits16);
                dst->smp[s].loop = tmp.loop;
                dst->smp[s].lstart = tmp.lstart;
                dst->smp[s].llen = tmp.llen;
            }
            rb->snprintf(dst->name, sizeof(dst->name), "%.17s copy",
                         src->name);
        }
        app.cur_ins = idx + 1;
        app.ifield = I_TITLE;
        app_changed();
        break;
    case 2: {                                   /* load a WAV */
        char path[MAX_PATH];
        if (!app_pick_file(path, sizeof(path), ui_tr(ROCKTRACK_LOAD_SAMPLE), ".wav"))
            return;
        if (!instr_current() && !instr_set_samples(app.cur_ins - 1, 1)) {
            app_message(ui_tr(ROCKTRACK_NO_MEMORY));
            return;
        }
        if (wav_load_sample(path, instr_current()) < 0)
            return;
        undo_clear();
        app_changed();
        break;
    }
    case 3:                                     /* delete */
        if (!instr_current())
            return;
        eng_lock();
        eng_drop(instr_current());
        struct instr *in = instr_current();
        song.ins[app.cur_ins - 1] = NULL;
        while (song.nins > 0 && !song.ins[song.nins - 1])
            song.nins--;
        eng_unlock();
        instr_free(in);
        undo_clear();
        app_changed();
        break;
    }
}

