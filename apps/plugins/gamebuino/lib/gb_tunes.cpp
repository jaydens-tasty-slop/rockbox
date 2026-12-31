/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tunes and songs (gb_tunes.h), made as they play; whole numbers only, for
 * the mixer's callback. */
#include "gb_tunes.h"

namespace Gamebuino_Meta {
namespace {

const int numVoices = 3;        /* a pattern's tunes */
const int stepFrames = 32;      /* pitch and volume change this often */
const int tickHz = 120;

struct Voice {
    const TuneSpec *tune;       /* NULL: silent */
    int note;
    uint32_t time;              /* in the note, frames */
    uint32_t phase, phase2;     /* a wave is 2^32; the phaser has two */
    uint32_t noise;
    int level;                  /* the noise, smoothed */
};

Voice voices[numVoices];
Voice effect;
const SongSpec *volatile song;
bool songLoops;
int pattern;
uint32_t noiseSeed = 1;

/* 1/16 Hz */
uint32_t pitch(const NoteSpec &n)
{
    static const uint16_t octave7[12] = {
        33488, 35479, 37589, 39824, 42192, 44701,
        47359, 50175, 53159, 56320, 59669, 63217
    };
    int note = (int)n.note;
    return octave7[note % 12] >> (5 - note / 12);
}

void start(Voice &v, const TuneSpec *tune)
{
    v.tune = tune;
    v.note = 0;
    v.time = 0;
}

void startPattern()
{
    const PatternSpec *p = song->patterns[pattern];
    for (int i = 0; i < numVoices; i++)
        start(voices[i], i < p->numTunes ? p->tunes[i] : 0);
}

/* 0 at a, `span` further on b */
int between(int a, int b, uint32_t at, uint32_t span)
{
    return a + (int)((int64_t)(b - a) * at / span);
}

/* t: 0 to 65535, once through the wave; +-16384 */
int triangle(int t)
{
    return abs(2 * t - 65536) / 2 - 16384;
}

int wave(Voice &v, WaveForm w, uint32_t step)
{
    int t = v.phase >> 16;

    switch (w) {
    case WaveForm::TRIANGLE:
        return triangle(t);
    case WaveForm::TILTED_SAW:
        return (t < 58982 ? t * 5 / 9 : (65535 - t) * 5) - 16384;
    case WaveForm::ORGAN:
        /* two humps, the second lower */
        return t < 32768 ? (3 * 16384 - abs(6 * t - 98304)) * 2 / 9
                         : (16384 - abs(4 * t - 196608)) * 2 / 9;
    case WaveForm::PHASER:
        v.phase2 += step - step / 110;
        return (triangle(t) * 2 + triangle(v.phase2 >> 16)) / 3;
    default:
        /* a new level several times a wave, so that a low note rumbles */
        if ((v.phase - v.noise) >> 28) {
            v.noise = v.phase;
            noiseSeed = noiseSeed * 1664525 + 1013904223;
            v.level = (v.level + (int)(noiseSeed >> 17) - 16384) / 2;
        }
        return v.level * 2;
    }
}

/* Adds a step of the voice; false once its tune has ended. */
bool addStep(Voice &v, int16_t *buf, int frames, int rate)
{
    const TuneSpec *tune = v.tune;
    if (!tune)
        return false;

    const uint32_t length = tune->noteDuration * rate / tickHz;
    const NoteSpec *n = &tune->notes[v.note];
    int vol = n->vol * 256;
    int freq = pitch(*n);

    switch (n->fx) {
    case Effect::SLIDE:
        if (v.note > 0) {
            vol = between(n[-1].vol * 256, vol, v.time, length);
            freq = between(pitch(n[-1]), freq, v.time, length);
        }
        break;
    case Effect::VIBRATO:
        /* a quarter of a semitone either way, 7.5 times a second */
        freq += freq * (triangle((v.time * 15 / 2 % rate) * 65535 / rate) / 256) / 4400;
        break;
    case Effect::DROP:
        freq = between(freq, 0, v.time, length);
        break;
    case Effect::FADE_IN:
        vol = between(0, vol, v.time, length);
        break;
    case Effect::FADE_OUT:
        vol = between(vol, 0, v.time, length);
        break;
    case Effect::ARPEGGIO_FAST: {
        int group = v.note & ~3;
        int at = (v.note * tune->noteDuration + v.time * tickHz / rate) /
                 (tune->noteDuration <= 8 ? 2 : 4) % 4;
        if (group + at < tune->numNotes)
            freq = pitch(tune->notes[group + at]);
        break;
    }
    default:
        break;
    }

    if (vol > 0) {
        uint32_t step = (uint32_t)(((uint64_t)freq << 28) / rate);
        for (int i = 0; i < frames; i++) {
            buf[i] += wave(v, n->wav, step) * vol >> 13;
            v.phase += step;
        }
    }

    v.time += frames;
    if (v.time >= length) {
        v.time -= length;
        if (++v.note == tune->numNotes) {
            v.note = tune->loopStart;
            if (v.note == tune->numNotes) {
                v.tune = 0;
                return false;
            }
        }
    }
    return true;
}

bool songStep(int16_t *buf, int frames, int rate)
{
    bool going = addStep(voices[0], buf, frames, rate);
    for (int i = 1; i < numVoices; i++)
        addStep(voices[i], buf, frames, rate);
    if (!going) {
        if (++pattern == song->numPatterns) {
            if (!songLoops) {
                song = 0;
                return false;
            }
            pattern = song->loopStart;
        }
        startPattern();
    }
    return true;
}

} // namespace

void Sound::fx(const TuneSpec *tune)
{
    if (!gb_audio_enabled())
        return;
    gb_audio_lock(1);
    start(effect, tune);
    gb_audio_lock(0);
    gb_audio_start();
}

void Sound::playSong(const SongSpec *s, bool loop)
{
    gb_audio_lock(1);
    song = s;
    songLoops = loop;
    pattern = 0;
    startPattern();
    gb_audio_lock(0);
    gb_audio_start();
}

void Sound::stopSong()
{
    gb_audio_lock(1);
    song = 0;
    gb_audio_lock(0);
}

bool Sound::isSongPlaying()
{
    return song != 0;
}

} // namespace Gamebuino_Meta

extern "C" int gb_tunes_fill(int16_t *buf, int frames, int rate)
{
    using namespace Gamebuino_Meta;
    bool playing = false;

    for (int i = 0; i < frames; i += stepFrames) {
        int n = min(stepFrames, frames - i);
        playing = effect.tune != 0;
        addStep(effect, buf + i, n, rate);
        if (song)
            playing |= songStep(buf + i, n, rate);
    }
    return playing;
}
