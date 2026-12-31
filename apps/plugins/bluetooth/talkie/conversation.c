/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "../multiplayer/mp_lobby.h"
#include "conversation.h"
#include "jitter.h"
#include "packet.h"
#include "resample.h"
#include "sound.h"
#include "test_signal.h"

/* The sound passes the resamplers in pieces, a whole number to a packet */
#define PIECE           RESAMPLE_MAX
#define FAST_PIECE      (PIECE * RESAMPLE_RATIO)        /* at 44.1 kHz */
#if SOUND_SAMPLES % RESAMPLE_MAX != 0
#error "a packet is not a whole number of pieces"
#endif
#define SPEAKER_LOW     2646    /* 60 ms: another packet is due */

/* Waiting to be sent, in packets. The link itself takes up to 200 ms, which
 * are 7; what is over that would only arrive later and later. */
#define WAITING_TOO_MANY 11
#define WAITING_FEW      8

#define PACKETS_BEFORE  3       /* 96 ms: the start of a word, which is over
                                 * before it is known to be speech */
#define REPORT_PACKETS  16      /* the listener reports every 0.5 s */
#define REPORT_LATE     (HZ * 3 / 2)
#define SOUND_LATE      (HZ / 2)
#define MANY_LOST       4       /* of REPORT_PACKETS */
#define AWAY            (HZ / 3)        /* ticks without a tick */
#define TURN_BEEP_DELAY (HZ / 10)       /* what is still in the speaker */

static struct conversation shown;
static struct talk talk;
static long now, last_tick;

static struct
{
    struct downsampler downsampler;
    struct adpcm_state encoder;
    int16_t samples[SOUND_SAMPLES];     /* the packet that fills up */
    int filled;
    uint8_t packets[PACKETS_BEFORE][SOUND_BYTES];
    int newest, kept;           /* of packets[] */
    uint16_t number;
#if TALKIE_TEST
    int left_out;
#endif
    bool leaving_out;           /* until fewer wait */
    bool told_talking;          /* what the other one knows */
    long began, reported;       /* ticks */
    int lost;                   /* the last report's */
} outgoing;

static struct
{
    struct jitter jitter;
    struct upsampler upsampler;
    int16_t samples[SOUND_SAMPLES];     /* the last played */
    int filled_in;              /* packets in a row that weren't there */
    bool talking, pushed;       /* what they told us */
    long came;                  /* the last packet, or the talk's start */
    int came_since_report, last_missing;
    long beep_at;               /* 0: none */
} incoming;

/* ---- From the microphone ---- */

static uint8_t *packet_before(int packets)
{
    return outgoing.packets[(outgoing.newest + PACKETS_BEFORE - packets)
                            % PACKETS_BEFORE];
}

/* One that is left out has a number too: the listener then knows */
static void send_sound(uint8_t *bytes)
{
    int waiting = mp_send_waiting();

    outgoing.leaving_out = waiting >= WAITING_TOO_MANY
                        || (outgoing.leaving_out && waiting > WAITING_FEW);
    sound_set_number(bytes, outgoing.number++);
#if TALKIE_TEST
    if (outgoing.leaving_out || !mp_send_latest(bytes, SOUND_BYTES))
        outgoing.left_out++;
#else
    if (!outgoing.leaving_out)
        mp_send_latest(bytes, SOUND_BYTES);
#endif
}

static void begin_sending(void)
{
    outgoing.began = outgoing.reported = now;
    outgoing.lost = 0;
    if (talk.mode == TALK_PUSH)         /* nothing from before the press */
        return;
    for (int i = MIN(outgoing.kept, PACKETS_BEFORE) - 1; i > 0; i--)
        send_sound(packet_before(i));
}

static void take_packet(bool key)
{
    bool was_sending = talk.sending;
    int decibels = loudness(outgoing.samples, SOUND_SAMPLES);

    shown.my_level = loudness_percent(decibels);
    outgoing.newest = (outgoing.newest + 1) % PACKETS_BEFORE;
    outgoing.kept++;
    sound_pack(packet_before(0), &outgoing.encoder, outgoing.samples,
               shown.my_level);
    if (!talk_update(&talk, (struct talk_input) {
            .decibels = decibels, .key = key,
            .other_heard = shown.hearing && shown.other_level > 0,
            .gives_way = !mp_is_host() }))
        return;
    if (!was_sending)
        begin_sending();
    send_sound(packet_before(0));
    outgoing.kept = 0;                  /* those are sent */
}

static void listen_to_microphone(bool key)
{
    int16_t recorded[FAST_PIECE];

    while (sound_read(recorded, FAST_PIECE))
    {
        downsample(&outgoing.downsampler, recorded,
                   outgoing.samples + outgoing.filled, PIECE);
        outgoing.filled += PIECE;
        if (outgoing.filled == SOUND_SAMPLES)
        {
            outgoing.filled = 0;
            take_packet(key);
        }
    }
}

/* Tried again at each tick until the session takes it */
static void tell_talking(void)
{
    uint8_t message[3] = { MESSAGE_TALK, talk.sending, talk.mode == TALK_PUSH };

    if (outgoing.told_talking != talk.sending
        && mp_send(message, sizeof(message)))
        outgoing.told_talking = talk.sending;
}

/* ---- To the speaker ---- */

/* A gap is filled with what was before, softer each time */
static void fill_in(void)
{
    int shift = incoming.filled_in++ < 2 ? 1 : 15;

    for (int i = 0; i < SOUND_SAMPLES; i++)
        incoming.samples[i] >>= shift;
}

/* After a gap the sound starts somewhere else: a step would click */
static void soften_step(int before)
{
    const int length = 32;
    int step = before - incoming.samples[0];

    for (int i = 0; i < length; i++)
    {
        int sample = incoming.samples[i] + step * (length - i) / length;
        incoming.samples[i] = MAX(MIN(sample, 32767), -32768);
    }
}

static void decode(const uint8_t *bytes)
{
    struct sound_packet packet;
    int before = incoming.samples[SOUND_SAMPLES - 1];

    if (!sound_unpack(&packet, bytes, SOUND_BYTES))
        return;
    adpcm_decode(&packet.start, packet.codes, SOUND_SAMPLES, incoming.samples);
    if (incoming.filled_in > 0)
        soften_step(before);
    incoming.filled_in = 0;
    shown.other_level = packet.level;
}

/* While both talk, the other one is softer: unless with headphones, what the
 * speaker plays goes back to them */
static void play_piece(const int16_t *samples)
{
    int16_t low[PIECE], high[FAST_PIECE];
    int shift = talk.sending && talk.mode != TALK_HEADPHONES ? 2 : 0;

    for (int i = 0; i < PIECE; i++)
        low[i] = samples[i] >> shift;
    upsample(&incoming.upsampler, low, high, PIECE);
    sound_play(high, FAST_PIECE);
}

static void play_samples(void)
{
    for (int i = 0; i < SOUND_SAMPLES; i += PIECE)
        play_piece(incoming.samples + i);
}

static void stop_hearing(void)
{
    shown.hearing = false;
    shown.other_level = 0;
    incoming.filled_in = 1;             /* the next one starts from silence */
    rb->memset(incoming.samples, 0, sizeof(incoming.samples));
}

static void feed_speaker(void)
{
    const uint8_t *bytes;

    while (sound_queued() < SPEAKER_LOW)
    {
        switch (jitter_take(&incoming.jitter, &bytes, now * (1000 / HZ)))
        {
        case JITTER_PACKET:
            shown.hearing = true;
            decode(bytes);
            break;
        case JITTER_MISSING:
            fill_in();
            break;
        case JITTER_END:
            stop_hearing();
            if (incoming.pushed)
                incoming.beep_at = now + TURN_BEEP_DELAY;
            return;
        case JITTER_NOTHING:
            if (shown.hearing)
                stop_hearing();
            return;
        }
        play_samples();
    }
}

/* "Over": it is the listener's turn */
static void beep_when_due(void)
{
    if (incoming.beep_at == 0 || TIME_BEFORE(now, incoming.beep_at))
        return;
    incoming.beep_at = 0;
    if (!talk.sending)
        rb->beep_play(1300, 70, 1500);
}

/* ---- Does it arrive? ---- */

static void report(void)
{
    int missing = incoming.jitter.missing + incoming.jitter.skipped;
    int lost = missing - incoming.last_missing;
    uint8_t message[2] = { MESSAGE_HEARD, MIN(lost, 255) };

    if (incoming.came_since_report < REPORT_PACKETS)
        return;
    mp_send_latest(message, sizeof(message));
    incoming.came_since_report = 0;
    incoming.last_missing = missing;
    shown.breaking_up = lost >= MANY_LOST;
}

static void judge_link(void)
{
    shown.link_away = mp_is_paused();
    if (shown.link_away)                /* the reports start anew after it */
        outgoing.reported = incoming.came = now;
    shown.not_getting_through = talk.sending
        && (TIME_AFTER(now, outgoing.reported + REPORT_LATE)
            || outgoing.lost >= MANY_LOST);
    if (!incoming.talking)
        shown.breaking_up = false;
    else if (TIME_AFTER(now, incoming.came + SOUND_LATE))
        shown.breaking_up = true;
}

/* ---- For the screen ---- */

static void take_talk(const uint8_t *data)
{
    incoming.talking = data[1] != 0;
    incoming.pushed = data[2] != 0;
    incoming.came = now;
    if (incoming.talking)
        incoming.beep_at = 0;
    else
        jitter_end(&incoming.jitter);
}

void conversation_message(const uint8_t *data, int size)
{
    now = *rb->current_tick;
    if (size == SOUND_BYTES && data[0] == MESSAGE_SOUND)
    {
        jitter_put(&incoming.jitter, data, size, now * (1000 / HZ));
        incoming.came = now;
        incoming.came_since_report++;
    }
    else if (size == 3 && data[0] == MESSAGE_TALK)
        take_talk(data);
    else if (size == 2 && data[0] == MESSAGE_HEARD)
    {
        outgoing.reported = now;
        outgoing.lost = data[1];
    }
}

void conversation_begin(void)
{
    enum talk_mode mode = talk.mode;    /* the last talk's */

    now = last_tick = *rb->current_tick;
    rb->memset(&outgoing, 0, sizeof(outgoing));
    rb->memset(&incoming, 0, sizeof(incoming));
    rb->memset(&shown, 0, sizeof(shown));
    rb->memset(&talk, 0, sizeof(talk));
    talk_set_mode(&talk, mode);
    jitter_reset(&incoming.jitter);
    stop_hearing();
    sound_open();
}

void conversation_end(void)
{
    sound_close();
}

/* A question was on the screen meanwhile */
static void come_back(void)
{
    sound_flush();
    talk_stop(&talk);
    outgoing.kept = outgoing.filled = 0;
}

void conversation_tick(bool key)
{
    now = *rb->current_tick;
    if (TIME_AFTER(now, last_tick + AWAY))
        come_back();
    last_tick = now;
    listen_to_microphone(key);
    tell_talking();
    feed_speaker();
    beep_when_due();
    report();
    judge_link();
    shown.mode = talk.mode;
    shown.muted = talk.muted;
    shown.sending = talk.sending && !shown.link_away;
    shown.stays_on = talk.stays_on;
}

#if TALKIE_TEST
void conversation_counts(struct conversation_counts *counts)
{
    *counts = (struct conversation_counts) {
        .numbered = outgoing.number, .left_out = outgoing.left_out,
        .waiting = mp_send_waiting(),
        .played = incoming.jitter.played, .missing = incoming.jitter.missing,
        .skipped = incoming.jitter.skipped,
        .too_late = incoming.jitter.too_late, .target = incoming.jitter.target,
    };
}
#endif

const struct conversation *conversation_state(void)
{
    return &shown;
}

void conversation_set_mode(enum talk_mode mode)
{
    talk_set_mode(&talk, mode);
}

void conversation_toggle_mute(void)
{
    talk.muted = !talk.muted;
}
