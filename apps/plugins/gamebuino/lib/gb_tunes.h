/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The note tunes and songs of Erwin Bonsma's extension of the Gamebuino-Meta
 * library, shaped like PICO-8's sound: Sound::fx(const TuneSpec *) and
 * Sound::playSong(). The game puts gb_tunes_fill in gb_game.synth. */
#ifndef GB_TUNES_H
#define GB_TUNES_H
#include "Gamebuino-Meta.h"

namespace Gamebuino_Meta {

/* semitones from C2, 65.4 Hz */
#define GB_OCTAVE(n) C##n, Cs##n, D##n, Ds##n, E##n, F##n, Fs##n, G##n, \
                     Gs##n, A##n, As##n, B##n
enum class Note : uint8_t {
    GB_OCTAVE(2), GB_OCTAVE(3), GB_OCTAVE(4), GB_OCTAVE(5), GB_OCTAVE(6), GB_OCTAVE(7)
};
#undef GB_OCTAVE

enum class WaveForm : uint8_t { TRIANGLE, TILTED_SAW, ORGAN, PHASER, NOISE };

enum class Effect : uint8_t {
    NONE,
    SLIDE,          /* from the note before to this one */
    VIBRATO,
    DROP,           /* down to nothing */
    FADE_IN,
    FADE_OUT,
    ARPEGGIO_FAST   /* the four notes of its group in turn */
};

struct NoteSpec {
    Note note;
    uint8_t vol;    /* 0 to 8 */
    WaveForm wav;
    Effect fx;
};

#define SILENCE NoteSpec { .note=Note::C2, .vol=0, .wav=WaveForm::TRIANGLE, .fx=Effect::NONE }

struct TuneSpec {
    uint8_t noteDuration;       /* in 1/120 s */
    uint8_t loopStart;          /* numNotes: it ends */
    uint8_t numNotes;
    const NoteSpec *notes;
};

/* As long as the first of its tunes */
struct PatternSpec {
    uint8_t numTunes;
    const TuneSpec *const *tunes;
};

struct SongSpec {
    uint8_t loopStart;
    uint8_t numPatterns;
    const PatternSpec *const *patterns;
};

} // namespace Gamebuino_Meta

extern "C" int gb_tunes_fill(int16_t *buf, int frames, int rate);

#endif
