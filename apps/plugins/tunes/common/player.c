/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "player.h"

/* 1024 frames are 23 ms. A quarter of a second in the ring outlasts any frame
 * the screens draw, and is short enough for a mute to be heard at once. */
#define CHUNK_FRAMES    1024
#define CHUNKS          12
#define LOW_CHUNKS      5       /* fewer ready: the screens draw nothing */
#define SILENT_FRAMES   128     /* played when nothing is ready */
#define SHORT_CHUNKS    2       /* so few ready: too much to make */
#define SHORT_OF_TIME   10      /* chunks in a row that didn't help */
#define WAIT_FOR_ROOM   (HZ / 50)
#define STACK_SIZE      (DEFAULT_STACK_SIZE + 0x800)

struct chunk {
    int frames;                 /* fewer than CHUNK_FRAMES: the last */
    struct moment moment;       /* at its start */
};

static const struct format *format;
static struct song song;
static bool has_song, is_playing;
static bool is_channel_started;
static uint8_t muted[MAX_CHANNELS];
static int rate;                /* the mixer's, which stays as it is */

/* The ring. `made` and `taken` only count up: chunk n is at n % CHUNKS, and
 * the one before `taken` is what is heard. */
static struct chunk chunks[CHUNKS];
static int16_t (*sound)[CHUNK_FRAMES * 2];
static volatile unsigned made, taken;
static volatile bool is_all_made;       /* no more after `made` */
static volatile bool is_all_heard;
static volatile int gaps;
static int short_of_time;
static const int16_t silence[SILENT_FRAMES * 2];

static unsigned int thread;
static volatile bool thread_leaves;
static long stack[STACK_SIZE / sizeof(long)];

#ifdef HAVE_PITCHCONTROL
static struct { int32_t pitch, stretch; } sound_before;
#endif

static void boost_cpu(bool on)
{
    static bool boosted;

    if (on != boosted)
        ui_boost_cpu(on);
    boosted = on;
}

/* ---- making it ---- */

static int chunks_ready(void)
{
    return made - taken;
}

/* The chunk that is heard must stay as it is, so one is never free */
static bool has_room(void)
{
    return chunks_ready() < CHUNKS - 1;
}

static void make_chunk(void)
{
    struct chunk *chunk = &chunks[made % CHUNKS];
    int16_t *frames = sound[made % CHUNKS];

    format->observe(&chunk->moment);
    chunk->frames = format->render(frames, CHUNK_FRAMES);
    if (chunk->frames > 0)
        made++;
    if (chunk->frames < CHUNK_FRAMES)
        is_all_made = true;             /* after `made`: the mixer looks */
}

/* Leave something out of the sound before it has gaps */
static void watch_supply(void)
{
    if (!is_channel_started || !is_playing || chunks_ready() > SHORT_CHUNKS)
        short_of_time = 0;
    else
        short_of_time++;
    if (short_of_time < SHORT_OF_TIME)
        return;
    short_of_time = 0;
    ui_log("short of time, %d gaps: %s", gaps,
           format->use_less() ? "make less" : "nothing to leave out");
}

static void sound_thread(void)
{
    while (!thread_leaves) {
        if (has_song && !is_all_made && has_room()) {
            make_chunk();
            watch_supply();
            rb->yield();
        } else
            rb->sleep(WAIT_FOR_ROOM);
    }
}

/* ---- the mixer takes it: an interrupt ---- */

static void take_chunk(const void **start, size_t *size)
{
    if (taken != made) {
        int index = taken % CHUNKS;

        *start = sound[index];
        *size = chunks[index].frames * 2 * sizeof(int16_t);
        taken++;
    } else if (is_all_made) {
        is_all_heard = true;
        *start = NULL;
        *size = 0;
    } else {
        gaps++;
        *start = silence;
        *size = sizeof(silence);
    }
}

static void start_channel(void)
{
    static const struct mixer_play_cbs callbacks = { .get_more = take_chunk };

    rb->mixer_channel_play_data(PCM_MIXER_CHAN_PLAYBACK, &callbacks, NULL, 0);
    is_channel_started = true;
}

static void stop_channel(void)
{
    rb->mixer_channel_stop(PCM_MIXER_CHAN_PLAYBACK);
    is_channel_started = false;
}

/* Forget what was made, for a new song or place */
static void empty_ring(void)
{
    stop_channel();
    made = taken = 0;
    is_all_made = is_all_heard = false;
}

/* ---- songs ---- */

static void apply_mutes(void)
{
    for (int i = 0; i < song.channels; i++)
        format->mute(i, muted[i]);
}

ui_text_id player_open(const char *path)
{
    ui_text_id problem;

    player_close();
    boost_cpu(true);
    memset(&song, 0, sizeof(song));
    memset(muted, 0, sizeof(muted));
    problem = format->open(path, &song);
    has_song = !problem;
    gaps = short_of_time = 0;
    boost_cpu(false);
    ui_log("open %s: %s, %ld ms, %d channels", path,
           problem ? ui_tr(problem) : "ok", song.length, song.channels);
    return problem;
}

void player_close(void)
{
    if (!has_song)
        return;
    ui_log("close after %d gaps", gaps);
    empty_ring();
    boost_cpu(false);
    is_playing = has_song = false;
    format->close();
}

bool player_has_song(void)
{
    return has_song;
}

const struct song *player_song(void)
{
    return &song;
}

/* With a full ring: a song's first picture takes longest to draw */
static void begin_sound(void)
{
    while (has_room() && !is_all_made)
        make_chunk();
    start_channel();
}

void player_play(bool play)
{
    if (!has_song || play == is_playing)
        return;
    is_playing = play;
    boost_cpu(play);
    if (is_channel_started)
        rb->mixer_channel_play_pause(PCM_MIXER_CHAN_PLAYBACK, play);
    else if (play)
        begin_sound();
}

bool player_is_playing(void)
{
    return is_playing;
}

void player_seek(long time)
{
    if (!has_song)
        return;
    empty_ring();
    boost_cpu(true);
    format->seek(MAX(time, 0));
    make_chunk();                       /* also paused: the screens show it */
    if (is_playing)
        begin_sound();
    else
        boost_cpu(false);
}

void player_set_loop(bool loops)
{
    format->set_loop(loops);
}

bool player_has_ended(void)
{
    return has_song && is_all_heard;
}

/* ---- what is heard ---- */

struct moment player_moment(void)
{
    unsigned heard = taken ? taken - 1 : 0;
    struct moment moment = chunks[heard % CHUNKS].moment;
    size_t waiting;

    if (!has_song || !made) {
        memset(&moment, 0, sizeof(moment));
        return moment;
    }
    waiting = rb->mixer_channel_get_bytes_waiting(PCM_MIXER_CHAN_PLAYBACK);
    if (taken && waiting) {
        int frames = chunks[heard % CHUNKS].frames -
                     (int)(waiting / (2 * sizeof(int16_t)));

        moment.time += ui_clamp(frames, 0, CHUNK_FRAMES) * 1000 / rate;
    }
    return moment;
}

bool player_is_ahead(void)
{
    return !is_playing || is_all_made || chunks_ready() >= LOW_CHUNKS;
}

/* ---- channels ---- */

bool player_is_muted(int channel)
{
    return muted[channel];
}

void player_toggle_mute(int channel)
{
    muted[channel] = !muted[channel];
    format->mute(channel, muted[channel]);
}

static bool is_solo(int channel)
{
    for (int i = 0; i < song.channels; i++)
        if (muted[i] == (i == channel))
            return false;
    return true;
}

void player_toggle_solo(int channel)
{
    bool was_solo = is_solo(channel);

    for (int i = 0; i < song.channels; i++)
        muted[i] = !was_solo && i != channel;
    apply_mutes();
}

bool player_any_muted(void)
{
    for (int i = 0; i < song.channels; i++)
        if (muted[i])
            return true;
    return false;
}

/* ---- the start and the end ---- */

static void remember_sound_settings(void)
{
#ifdef HAVE_PITCHCONTROL
    sound_before.pitch = rb->sound_get_pitch();
    sound_before.stretch = rb->dsp_get_timestretch();
    rb->sound_set_pitch(PITCH_SPEED_100);
    rb->dsp_set_timestretch(PITCH_SPEED_100);
#endif
}

static void restore_sound_settings(void)
{
#ifdef HAVE_PITCHCONTROL
    rb->sound_set_pitch(sound_before.pitch);
    rb->dsp_set_timestretch(sound_before.stretch);
#endif
}

static bool start_thread(void)
{
    thread_leaves = false;
    thread = rb->create_thread(sound_thread, stack, sizeof(stack), 0, "tunes"
                               IF_PRIO(, PRIORITY_PLAYBACK) IF_COP(, CPU));
    return thread != 0;
}

bool player_start(const struct format *the_format)
{
    size_t size;
    char *memory;

    format = the_format;
    rb->talk_force_shutup();
    rb->audio_stop();
#if INPUT_SRC_CAPS != 0
    rb->audio_set_input_source(AUDIO_SRC_PLAYBACK, SRCF_PLAYBACK);
    rb->audio_set_output_source(AUDIO_SRC_PLAYBACK);
#endif
    memory = rb->plugin_get_audio_buffer(&size);
    if (!memory || size < CHUNKS * sizeof(*sound))
        return false;
    ALIGN_BUFFER(memory, size, 32);
    sound = (void *)memory;
    memory += CHUNKS * sizeof(*sound);
    size -= CHUNKS * sizeof(*sound);
    rate = rb->mixer_get_frequency();
    ui_log("%d bytes for songs, %d Hz", (int)size, rate);
    remember_sound_settings();
    /* a pause of the music leaves the mixer's channel faded out */
    rb->pcmbuf_fade(false, true);
    if (format->start(memory, size, rate) && start_thread())
        return true;
    restore_sound_settings();
    return false;
}

void player_stop(void)
{
    if (!thread)
        return;
    thread_leaves = true;
    rb->thread_wait(thread);
    thread = 0;
    player_close();
    format->stop();
    restore_sound_settings();
}
