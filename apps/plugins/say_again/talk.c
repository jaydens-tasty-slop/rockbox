/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "talk.h"
#include "groove.h"
#include "saved.h"
#include "speaker.h"
#include "lib/ui/ui.h"

/* After it has spoken: the room is still ringing with it */
#define PAUSE_AFTER     (HZ / 5)

static enum talk_state state;
static bool paused;

static void play_noise(enum noise noise)
{
    noise_start(noise, speaker_rate());
    speaker_play(noise_read);
}

#if HAVE_EAR

#define LEAST_SECONDS   2               /* of speech there must be room for */

static struct speech speech;
static enum voice voice;
static bool ear_is_open;
static long silent_since;
static long phrase_ended;               /* its last sample was recorded */
static enum keeping keep_result = KEEP_GOES_ON;
/* Where the music was when it was stopped */
static struct { bool was_playing; unsigned long elapsed, offset; } music;

/* ---- the two sides ---- */

static void open_ear(void)
{
    phrase_wait();
    ear_open();
    ear_is_open = true;
    state = TALK_WAITING;
}

static void close_ear(void)
{
    if (ear_is_open)
        ear_close();
    ear_is_open = false;
}

static int read_speech(int16_t *samples, int count)
{
    return speech_read(&speech, samples, count);
}

static void speak(enum voice new_voice)
{
    close_ear();
    speaker_stop();
    voice = new_voice;
    speech_start(&speech, phrase_last(), voice, speaker_rate());
    speaker_play(read_speech);
    state = TALK_SPEAKING;
}

/* For a run on a player: all there is to know about a phrase */
static void log_phrase(const struct recording *phrase)
{
    int room, least;

    phrase_levels(&room, &least);
    ui_log("phrase %d ms, peak %d, room %d, speech from %d",
           phrase->count * 1000 / phrase->rate, phrase->peak, room, least);
    (void)phrase;                       /* a normal build logs nothing */
}

static void hush(void)
{
    speaker_stop();
    silent_since = *rb->current_tick;
}

/* ---- starting and stopping ---- */

static void remember_music(void)
{
    const struct mp3entry *track = rb->audio_current_track();

    music.was_playing = track && music_is_playing();
    if (music.was_playing) {
        music.elapsed = track->elapsed;
        music.offset = track->offset;
    }
}

bool talk_start(void)
{
    size_t size;
    char *memory;
    int room;

    remember_music();
    hush();
    memory = rb->plugin_get_audio_buffer(&size);
    room = memory && size > EAR_MEMORY
         ? (size - EAR_MEMORY) / sizeof(int16_t) : 0;
    if (room < LEAST_SECONDS * ear_rate()) {
        rb->plugin_release_audio_buffer();
        return false;
    }
    ear_init(memory);
    phrase_set_sensitivity(saved.sensitivity);
    phrase_init((int16_t *)(memory + EAR_MEMORY), room, ear_rate());
    open_ear();
    return true;
}

static void finish_keeping(void)
{
    while (state == TALK_KEEPING)
        talk_tick(*rb->current_tick);
}

void talk_stop(bool with_music)
{
    if (state == TALK_OFF)
        return;
    finish_keeping();
    close_ear();
    speaker_stop();
    state = TALK_OFF;
    rb->plugin_release_audio_buffer();
    if (with_music && music.was_playing)
        rb->audio_play(music.elapsed, music.offset);
}

void talk_pause(void)
{
    paused = true;
    hush();
    if (state == TALK_OFF)
        return;
    finish_keeping();
    close_ear();
}

void talk_resume(void)
{
    paused = false;
    if (state != TALK_OFF)
        open_ear();
}

/* ---- going on ---- */

static void listen(void)
{
    static int16_t block[PHRASE_BLOCK];

    while (ear_read(block)) {
        if (ui_is_speaking())           /* not to repeat that */
            continue;
        switch (phrase_hear(block)) {
        case HEARING_SPEECH:
            state = TALK_HEARING;
            break;
        case HEARING_COMPLETE:
            phrase_ended = *rb->current_tick;
            log_phrase(phrase_last());
            speak(voice_for_phrase(saved.voice));
            return;
        default:
            state = TALK_WAITING;
            break;
        }
    }
}

static void log_answer(void)
{
    if (phrase_ended)
        ui_log("answered after %ld ms, spoke %ld ms",
               (speaker_started() - phrase_ended) * (1000 / HZ),
               (silent_since - speaker_started()) * (1000 / HZ));
    phrase_ended = 0;
}

static void wait_for_silence(long now)
{
    if (speaker_is_on())
        silent_since = now;
    else if (now - silent_since >= PAUSE_AFTER) {
        log_answer();
        open_ear();
    }
}

static void write_more(long now)
{
    enum keeping result = keep_more();

    if (result == KEEP_GOES_ON)
        return;
    keep_result = result;
    silent_since = now;
    state = TALK_NOISE;
}

void talk_tick(long now)
{
    if (paused && state != TALK_KEEPING)
        return;
    switch (state) {
    case TALK_WAITING:
    case TALK_HEARING:
        listen();
        break;
    case TALK_SPEAKING:
    case TALK_NOISE:
        wait_for_silence(now);
        break;
    case TALK_KEEPING:
        write_more(now);
        break;
    default:
        break;
    }
}

int talk_heard_loudness(void)
{
    return ear_is_open ? phrase_loudness() : 0;
}

/* ---- the last phrase ---- */

bool talk_has_phrase(void)
{
    return state != TALK_OFF && state != TALK_HEARING && phrase_last();
}

void talk_repeat(enum voice new_voice)
{
    if (!talk_has_phrase() || state == TALK_KEEPING)
        return;
    phrase_ended = 0;
    speak(voice_for_phrase(new_voice));
}

enum voice talk_voice(void)
{
    return voice;
}

void talk_keep(void)
{
    if (!talk_has_phrase() || state == TALK_KEEPING)
        return;
    close_ear();
    hush();
    if (keep_start(phrase_last(), voice))
        state = TALK_KEEPING;
    else {
        keep_result = KEEP_FAILED;
        state = TALK_NOISE;
    }
}

enum keeping talk_keep_result(void)
{
    enum keeping result = keep_result;

    keep_result = KEEP_GOES_ON;
    return result;
}

static bool may_make_noise(void)
{
    if (state == TALK_OFF)
        return !music_is_playing();
    if (state != TALK_WAITING && state != TALK_NOISE)
        return false;
    close_ear();
    state = TALK_NOISE;
    return true;
}

#else /* no microphone: it only has its own noises */

void talk_stop(bool with_music)
{
    (void)with_music;
    speaker_stop();
}

void talk_pause(void)
{
    paused = true;
    speaker_stop();
}

void talk_resume(void)
{
    paused = false;
}

void talk_tick(long now)
{
    (void)now;
}

int talk_heard_loudness(void)
{
    return 0;
}

static bool may_make_noise(void)
{
    return !music_is_playing();
}
#endif /* HAVE_EAR */

enum talk_state talk_state(void)
{
    return state;
}

void talk_make_noise(enum noise noise)
{
    if (noise != NOISE_NONE && !paused && may_make_noise())
        play_noise(noise);
}
