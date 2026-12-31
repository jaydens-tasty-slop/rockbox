/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player sound.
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
#include "plugin.h"
#include "sound.h"
#include "mpa.h"
#include "stats.h"
#include "worker.h"

#define CHANNEL PCM_MIXER_CHAN_PLAYBACK

static const struct aformat *fmt;
static struct dsp_config *dsp;
static uint32_t out_rate;
static uint32_t in_rate;                /* the DSP's input rate */
static int in_channels;                 /* and channels */

/* Ring of stereo frames, as long as the memory allows; written here, read
 * by the mixer callback. The counts run on; each side keeps its place. */
static int16_t *ring;
static uint32_t ring_frames;
static volatile uint32_t ring_rd, ring_wr;
static uint32_t rd_pos, wr_pos;
static volatile uint32_t played;        /* frames handed to the mixer */
static volatile bool last_silent;       /* the mixer holds silence */
static int16_t silence[MIX_FRAME_SAMPLES * 2];

/* Decoding: from the compressed input into a queue of parts, which the
 * DSP takes into the ring. MPEG audio decodes on the second core where
 * there is one (worker.h), ahead while this core decodes the pictures;
 * then the decoder's run owns what it reads and writes while
 * worker_busy(), and the queue's places and parts pass between the cores
 * with barriers. The second core's stack and the queue come from the
 * ring's memory above RING_KEEP_MS: the ring alone plays on while a
 * picture decodes (up to ~70 ms), and the queue should hold a picture's
 * time of sound so that this core finds it decoded. With less room than
 * QUEUE_MIN parts this core waits for each part, longer than it would
 * take to decode it (on the device, beside Bluetooth), so it decodes. */
#define QUEUE_PARTS     8               /* at most */
#define QUEUE_MIN       4
#define RING_KEEP_MS    100
#define DECODER_STACK   2560            /* mpa_decode()'s ~1.9 KB, and more */

struct part {
    int16_t *pcm;
    uint32_t frames;
    uint32_t rate;                      /* 0: the format's */
    int channels;
};
static struct part parts[QUEUE_PARTS];
static uint32_t nparts;
/* Places of the parts taken here and decoded there, 0 to 2 nparts - 1
 * (full and empty differ); part q is parts[q % nparts] */
static volatile uint32_t q_rd, q_wr;
static bool holding;                    /* the DSP reads q_rd's part */

static uint8_t *in;                     /* compressed input */
static uint32_t in_size;
static volatile uint32_t in_fill;       /* written by this core... */
static volatile uint32_t in_used;       /* ...and up to here decoded */
static volatile bool ran_dry;           /* the decoder wants more input */
static uint32_t pcm_frames;             /* room in a part */
static struct dsp_buffer src;

static uint32_t start_ms;               /* nothing earlier plays */
static uint32_t base_ms;                /* the time of the ring's start */
static bool timed;                      /* base_ms is known */
static uint32_t first_ms;               /* the first packet's time */
static uint32_t drop;                   /* frames still to drop */
static bool eos;

static void get_more(const void **start, size_t *size)
{
    uint32_t avail = ring_wr - ring_rd;

    if (avail == 0)
    {
        /* underrun: the clock stops until data comes */
        if (!eos)
            stats_underrun();
        last_silent = true;
        *start = silence;
        *size = sizeof(silence);
        return;
    }
    uint32_t frames = MIN(avail, ring_frames - rd_pos);
    /* At most one mixer frame, all of which the mixer has used when it
     * asks again: the writer then never overwrites what it still reads. */
    frames = MIN(frames, MIX_FRAME_SAMPLES);
    last_silent = false;
    *start = &ring[rd_pos * 2];
    *size = frames * 4;
    rd_pos = rd_pos + frames == ring_frames ? 0 : rd_pos + frames;
    ring_rd += frames;
    played += frames;
    if (!eos)
        stats_sound_left(avail - frames);
}

static const struct mixer_play_cbs mixer_cbs = {
    .get_more = get_more,
};

static uint32_t q_next(uint32_t place)
{
    return place + 1 == 2 * nparts ? 0 : place + 1;
}

static uint32_t queued(void)
{
    return (q_wr + 2 * nparts - q_rd) % (2 * nparts);
}

static uint32_t ring_free(void)
{
    uint32_t used = ring_wr - ring_rd + MIX_FRAME_SAMPLES;
    return used < ring_frames ? ring_frames - used : 0;
}

/* Input: whole blocks, at least 2 KB of them when blocks are small; MPEG
 * frames: room for one and the next's header (a start is checked against
 * that) */
static uint32_t input_size(const struct aformat *format)
{
    if (format->codec == AC_MPA)
        return MPA_MAX_FRAME + 4;
    return MAX(format->block_align,
               2048 / format->block_align * format->block_align);
}

static uint32_t output_frames(const struct aformat *format)
{
    if (format->codec == AC_MPA)
        return MPA_PART_SAMPLES;
    return input_size(format) / format->block_align * format->samples_per_block;
}

size_t sound_work_size(const struct aformat *format)
{
    size_t size = ALIGN_UP(input_size(format), 4) +
                  output_frames(format) * 2 * 2;
    if (format->codec == AC_MPA)
        size += ALIGN_UP(mpa_state_size(), 4);
    return size;
}

static void decode_run(void);

static void set_input(uint32_t rate, int channels)
{
    if (rate == in_rate && channels == in_channels)
        return;
    in_rate = rate;
    in_channels = channels;
    rb->dsp_configure(dsp, DSP_SET_FREQUENCY, rate);
    rb->dsp_configure(dsp, DSP_SET_STEREO_MODE,
                      channels == 2 ? STEREO_INTERLEAVED : STEREO_MONO);
}

/* The input, the first part and the decoder's state in the work memory; the
 * queue's other parts and the ring in the ring's */
static void divide_memory(const struct aformat *format, uint8_t *ring_buf,
                          size_t ring_size, void *work)
{
    in_size = input_size(format);
    pcm_frames = output_frames(format);
    in = work;
    parts[0].pcm = (int16_t *)ALIGN_UP((uintptr_t)in + in_size, 4);
    nparts = 1;
    if (format->codec == AC_MPA)
        mpa_init((uint8_t *)parts[0].pcm + pcm_frames * 4);

    const size_t part = pcm_frames * 4;
    const size_t keep = RING_KEEP_MS * out_rate / 1000 * 4;
    void *stack = NULL;
    if (format->codec == AC_MPA &&
        ring_size >= keep + DECODER_STACK + (QUEUE_MIN - 1) * part)
        stack = ring_buf;
    if (worker_start(decode_run, stack, DECODER_STACK))
    {
        ring_buf += DECODER_STACK;
        ring_size -= DECODER_STACK;
        while (nparts < QUEUE_PARTS && ring_size >= keep + part)
        {
            parts[nparts++].pcm = (int16_t *)ring_buf;
            ring_buf += part;
            ring_size -= part;
        }
    }
    ring = (int16_t *)ring_buf;
    ring_frames = ring_size / 4;
}

bool sound_init(const struct aformat *format, void *ring_buf, size_t ring_size,
                void *work, size_t work_size)
{
    fmt = format;
    if (ring_size / 4 < 4 * MIX_FRAME_SAMPLES ||
        work_size < sound_work_size(format))
        return false;

    out_rate = rb->mixer_get_frequency();
    divide_memory(format, ring_buf, ring_size, work);

    dsp = rb->dsp_get_config(CODEC_IDX_AUDIO);
    rb->dsp_configure(dsp, DSP_SET_OUT_FREQUENCY, out_rate);
#ifdef HAVE_PITCHCONTROL
    rb->sound_set_pitch(PITCH_SPEED_100);
    rb->dsp_set_timestretch(PITCH_SPEED_100);
#endif
    rb->dsp_configure(dsp, DSP_RESET, 0);
    rb->dsp_configure(dsp, DSP_SET_SAMPLE_DEPTH, 16);
    in_rate = 0;
    set_input(format->rate ? format->rate : 44100, format->channels);
#if INPUT_SRC_CAPS != 0
    rb->audio_set_input_source(AUDIO_SRC_PLAYBACK, SRCF_PLAYBACK);
    rb->audio_set_output_source(AUDIO_SRC_PLAYBACK);
#endif
    sound_reset(0);
    return true;
}

void sound_close(void)
{
    rb->mixer_channel_stop(CHANNEL);
    worker_stop();
    rb->dsp_configure(dsp, DSP_FLUSH, 0);
}

void sound_reset(uint32_t ms)
{
    rb->mixer_channel_stop(CHANNEL);
    while (worker_busy())
        ;
    ring_rd = ring_wr = rd_pos = wr_pos = played = 0;
    last_silent = true;
    start_ms = base_ms = ms;
    timed = false;
    drop = 0;
    q_rd = q_wr = 0;
    holding = false;
    in_fill = in_used = 0;
    ran_dry = true;
    src.remcount = 0;
    eos = false;
    if (fmt->codec == AC_MPA)
        mpa_reset();
    rb->dsp_configure(dsp, DSP_FLUSH, 0);
}

/* Microsoft IMA ADPCM: per channel a header (first sample, step index),
 * then 4-byte groups of 8 samples, channels interleaved group by group.
 * QuickTime's: per channel 34-byte blocks of 64 samples (the predictor's
 * top 9 bits and the index, then the nibbles), channels one after the
 * other. */
static const int16_t ima_steps[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41,
    45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190,
    209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724,
    796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272,
    2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
    7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500,
    20350, 22385, 24623, 27086, 29794, 32767
};
static const int8_t ima_index[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8
};

static inline int16_t ima_sample(int *predictor, int *index, unsigned nibble)
{
    int step = ima_steps[*index];
    int diff = step >> 3;

    if (nibble & 1)
        diff += step >> 2;
    if (nibble & 2)
        diff += step >> 1;
    if (nibble & 4)
        diff += step;
    *predictor = (nibble & 8) ? MAX(*predictor - diff, -32768)
                              : MIN(*predictor + diff, 32767);
    *index = MIN(MAX(*index + ima_index[nibble], 0), 88);
    return *predictor;
}

static void ima_wav_block(const uint8_t *data, int16_t *out)
{
    int channels = fmt->channels;
    int predictor[2], index[2];

    for (int channel = 0; channel < channels; channel++, data += 4)
    {
        predictor[channel] = (int16_t)(data[0] | (data[1] << 8));
        index[channel] = MIN(data[2], 88);
        out[channel] = predictor[channel];
    }
    out += channels;
    for (uint32_t sample = 1; sample < fmt->samples_per_block;
         sample += 8, out += 8 * channels)
    {
        for (int channel = 0; channel < channels; channel++)
        {
            int16_t *to = out + channel;
            for (int byte = 0; byte < 4; byte++, data++, to += 2 * channels)
            {
                to[0] = ima_sample(&predictor[channel], &index[channel],
                                   *data & 15);
                to[channels] = ima_sample(&predictor[channel],
                                          &index[channel], *data >> 4);
            }
        }
    }
}

static void ima_qt_block(const uint8_t *data, int16_t *out)
{
    int channels = fmt->channels;

    for (int channel = 0; channel < channels; channel++, data += 34)
    {
        int predictor = (int16_t)((data[0] << 8) | (data[1] & 0x80));
        int index = MIN(data[1] & 0x7f, 88);
        int16_t *to = out + channel;
        for (int byte = 0; byte < 32; byte++, to += 2 * channels)
        {
            to[0] = ima_sample(&predictor, &index, data[2 + byte] & 15);
            to[channels] = ima_sample(&predictor, &index, data[2 + byte] >> 4);
        }
    }
}

static void decode_pcm(const uint8_t *data, uint32_t bytes, int16_t *pcm)
{
    const uint32_t samples = bytes / (fmt->bits / 8);

    if (fmt->bits == 8)
        for (uint32_t i = 0; i < samples; i++)
            pcm[i] = (data[i] - 128) << 8;
    else if (fmt->big_endian)
        for (uint32_t i = 0; i < samples; i++)
            pcm[i] = (data[2 * i] << 8) | data[2 * i + 1];
    else
        rb->memcpy(pcm, data, bytes);
}

static void decode_ima(const uint8_t *data, uint32_t blocks, int16_t *pcm)
{
    for (; blocks > 0; blocks--)
    {
        if (fmt->codec == AC_IMA_WAV)
            ima_wav_block(data, pcm);
        else
            ima_qt_block(data, pcm);
        data += fmt->block_align;
        pcm += fmt->samples_per_block * fmt->channels;
    }
}

/* Decode the next part from the input (frames 0: bytes were skipped).
 * Returns false if the input holds too little. */
static bool decode_part(struct part *part)
{
    const uint8_t *data = in + in_used;
    const uint32_t len = in_fill - in_used;
    uint32_t bytes;

    part->rate = 0;
    if (fmt->codec == AC_MPA)
    {
        struct mpa_frame frame;
        bytes = mpa_decode(data, len, part->pcm, &frame);
        if (bytes == 0 && frame.samples == 0)
            return false;
        part->frames = frame.samples;
        part->rate = frame.rate;
        part->channels = frame.channels;
    }
    else
    {
        const uint32_t blocks = MIN(len / fmt->block_align,
                                    pcm_frames / fmt->samples_per_block);
        if (blocks == 0)
            return false;
        bytes = blocks * fmt->block_align;
        part->frames = blocks * fmt->samples_per_block;
        if (fmt->codec == AC_PCM)
            decode_pcm(data, bytes, part->pcm);
        else
            decode_ima(data, blocks, part->pcm);
    }
    in_used += bytes;
    return true;
}

/* The decoder's run: parts into the queue until it is full or the input
 * holds too little */
static void decode_run(void)
{
    while (queued() < nparts)
    {
        struct part *part = &parts[q_wr % nparts];
        if (!decode_part(part))
        {
            ran_dry = true;
            return;
        }
        if (part->frames)
        {
            worker_barrier();
            q_wr = q_next(q_wr);
        }
    }
}

/* The queue's next part to the DSP (the one it read is done). Returns
 * false if none is decoded. */
static bool next_part(void)
{
    if (holding)
    {
        worker_barrier();
        q_rd = q_next(q_rd);
        holding = false;
    }
    if (q_rd == q_wr)
        return false;
    worker_barrier();
    const struct part *part = &parts[q_rd % nparts];
    holding = true;
    if (part->rate)
        set_input(part->rate, part->channels);
    if (!timed)
    {
        /* the first samples: drop those before the start */
        if (first_ms < start_ms)
            drop = (uint64_t)(start_ms - first_ms) * in_rate / 1000;
        base_ms = MAX(first_ms, start_ms);
        timed = true;
    }
    uint32_t skip = MIN(drop, part->frames);
    drop -= skip;
    src.remcount = part->frames - skip;
    src.pin[0] = src.pin[1] = part->pcm + skip * in_channels;
    src.proc_mask = 0;
    return true;
}

/* Run the pending input through the DSP into the ring. Returns false if
 * nothing moved (the ring is full). */
static bool process(void)
{
    uint32_t room = MIN(ring_free(), ring_frames - wr_pos);
    if (room == 0)
        return false;

    struct dsp_buffer dst;
    int32_t before = src.remcount;
    dst.remcount = 0;
    dst.bufcount = room;
    dst.p16out = &ring[wr_pos * 2];
    rb->dsp_process(dsp, &src, &dst, true);
    wr_pos = wr_pos + dst.remcount == ring_frames ? 0 : wr_pos + dst.remcount;
    ring_wr += dst.remcount;
    return dst.remcount > 0 || src.remcount != before;
}

/* With the decoder idle: drop the input it used up, read more if it ran
 * dry, and start its next run. Returns false once the stream has ended
 * and the decoder has had all of it. */
static bool feed(struct movie *movie, struct stream *stream)
{
    if (in_used)
    {
        in_fill -= in_used;
        rb->memmove(in, in + in_used, in_fill);
        in_used = 0;
    }
    while (ran_dry)
    {
        if (eos)
            return false;
        if (stream->left == 0)
        {
            struct packet packet;
            if (!movie->ops->next(movie, stream, &packet))
            {
                eos = true;
                return false;
            }
            if (!timed && in_fill == 0)
                first_ms = packet.ms;
            continue;
        }
        if (in_fill == in_size)
        {
            in_fill = 0;    /* undecodable: start over */
            continue;
        }
        int32_t got = demux_read(stream, in + in_fill, in_size - in_fill);
        if (got > 0)
        {
            in_fill += got;
            ran_dry = false;
        }
    }
    worker_run();
    return true;
}

bool sound_fill(struct movie *movie, struct stream *stream)
{
    bool more = true;               /* the decoder has more to give */

    for (;;)
    {
        /* the decoder works on while the queue has room (on the second
           core while this one goes on) */
        if (more && !worker_busy() && queued() < nparts)
            more = feed(movie, stream);
        if (src.remcount > 0)
        {
            if (!process())
                return true;        /* the ring is full */
            continue;
        }
        if (next_part())
            continue;
        if (!more)
            return false;
        if (worker_busy())
        {
            /* its next part is on the way */
            uint32_t started = stats_us();
            while (q_rd == q_wr && worker_busy())
                ;
            stats_time(ST_DECODER, started);
        }
    }
}

bool sound_drained(void)
{
    return eos && src.remcount <= 0 && q_rd == q_wr && ring_wr == ring_rd;
}

void sound_play(bool play)
{
    if (rb->mixer_channel_status(CHANNEL) == CHANNEL_STOPPED)
    {
        if (!play)
            return;
        rb->mixer_channel_set_amplitude(CHANNEL, MIX_AMP_UNITY);
        rb->mixer_channel_play_data(CHANNEL, &mixer_cbs, NULL, 0);
    }
    else
        rb->mixer_channel_play_pause(CHANNEL, play);
}

uint32_t sound_clock_ms(void)
{
    rb->pcm_play_lock();
    uint32_t frames = played;
    if (!last_silent)
    {
        uint32_t waiting = rb->mixer_channel_get_bytes_waiting(CHANNEL) / 4;
        frames -= MIN(waiting, frames);
    }
    rb->pcm_play_unlock();
    return base_ms + (uint64_t)frames * 1000 / out_rate;
}

uint32_t sound_ring_ms(void)
{
    return (uint64_t)ring_frames * 1000 / out_rate;
}
