/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Reads a MIDI file. All its tracks become one, in the order of time, with
 * only what the synthesizer knows. What it doesn't know is worked in here:
 * the sustain pedal holds notes back from ending, and expression goes into
 * the volume.
 *
 * Only the file itself is kept, which is the smallest form a song has. It is
 * gone through once or twice as it is opened, and then a little ahead of what
 * is heard: what comes out goes into two rings.
 *
 * Every number in the file is checked: a damaged one plays as far as it
 * goes. */
#include "midi.h"
#include "../common/words.h"

#define MOST_TRACKS     256
#define DEFAULT_TEMPO   500000                  /* us a beat */
#define FASTEST_TEMPO   20000
#define LONGEST_GAP     60000000ULL             /* us without an event */
#define LONGEST_SONG    (4 * 3600 * 1000L)      /* ms */
#define LOWEST_KEY      12      /* the pitch wheel moves a note by up to */
#define HIGHEST_KEY     115     /* 12, which must stay on the scale */
#define WIDEST_BEND     12
#define FULL_VOLUME     127
#define DEFAULT_VOLUME  100
#define EVENTS_AHEAD    1024            /* in the ring */
#define MOST_AT_ONCE    256             /* events from one message */
#define NOTES_KEPT      EVENTS_AHEAD    /* none is lost before it is heard */
#define STILL_HELD      UINT16_MAX      /* the length of a note so far */

enum {                                          /* controllers */
    CONTROL_DATA = 6, CONTROL_VOLUME = 7, CONTROL_PAN = 10,
    CONTROL_EXPRESSION = 11, CONTROL_PEDAL = 64, CONTROL_FIRST_PARAMETER = 98,
    CONTROL_LAST_PARAMETER = 101, CONTROL_SOUND_OFF = 120,
    CONTROL_RESET = 121, CONTROL_NOTES_OFF = 123,
};

enum { META_TEXT = 1, META_COPYRIGHT, META_NAME, META_INSTRUMENT, META_LYRIC,
       META_END = 0x2f, META_TEMPO = 0x51 };

/* A track of the file as it is read */
struct reader {
    const uint8_t *at, *end;
    uint32_t next_tick;
    uint8_t status;
    bool is_first;
};

struct channel {
    uint8_t volume, expression, program;
    bool pedal;
    bool held[MIDI_KEYS];               /* released, but the pedal is down */
    int open[MIDI_KEYS];                /* the note's number + 1; 0: none */
};

struct midi_song midi_song;

static struct reader readers[MOST_TRACKS];
static int reader_count;
static struct channel channels[MIDI_CHANNELS];
static bool has_fixed_time;             /* tempo changes mean nothing */

static const uint8_t *file_tracks, *file_end;
static enum { FIRST_TIME, FOR_TEMPOS, TO_PLAY } purpose;
static struct event events[EVENTS_AHEAD];
static struct note notes[NOTES_KEPT];
static struct tempo_change *tempos;
/* So far; the last ones are in the rings */
static int event_count, note_count, tempo_count;
static int events_taken;
static int channels_ended;

static uint32_t now;                    /* ticks */
static uint32_t skipped;                /* ticks, of silence */
static uint32_t last_event;             /* the tick of it */
static uint32_t last_note;              /* the tick it ends */
static long length;                     /* ms, until then */
static uint32_t beat_time;
static uint64_t time_units;             /* us x ticks_a_beat */

static long time_now(void)
{
    return time_units / ((uint64_t)midi_song.ticks_a_beat * 1000);
}

/* ---- what the synthesizer gets ---- */

static void emit(int status, int data1, int data2)
{
    events[event_count % EVENTS_AHEAD] = (struct event){
        now - last_event, status, data1, data2,
    };
    event_count++;
    last_event = now;
}

static void end_note(int number, int key)
{
    struct channel *channel = &channels[number];

    last_note = now;
    length = time_now();

    channel->held[key] = false;
    if (number != DRUM_CHANNEL)
        emit(MIDI_NOTE_OFF | number, key, 0);
}

static void close_note(struct channel *channel, int key)
{
    int number = channel->open[key] - 1;

    if (number >= midi_file_first_note()) {
        struct note *note = &notes[number % NOTES_KEPT];

        note->length = MIN(time_now() - (long)note->start, UINT16_MAX);
    }
    channel->open[key] = 0;
}

static void note_what_is_used(int number, int key)
{
    if (!(midi_song.channels_used & 1 << number))
        midi_song.programs[number] = channels[number].program;
    midi_song.channels_used |= 1 << number;
    if (number == DRUM_CHANNEL) {
        midi_song.drum_keys[key] = true;
        return;
    }
    midi_song.lowest_key = MIN(midi_song.lowest_key, key);
    midi_song.highest_key = MAX(midi_song.highest_key, key);
    midi_song.program_keys[channels[number].program] |=
        1u << (key / KEYS_IN_GROUP);
}

static void press(int number, int key, int velocity)
{
    struct channel *channel = &channels[number];

    close_note(channel, key);
    channel->held[key] = false;
    emit(MIDI_NOTE_ON | number, key, velocity);
    note_what_is_used(number, key);
    notes[note_count % NOTES_KEPT] = (struct note){
        .start = time_now(), .length = STILL_HELD, .key = key,
        .channel = number,
    };
    channel->open[key] = ++note_count;
}

static void release(int number, int key)
{
    struct channel *channel = &channels[number];

    close_note(channel, key);
    if (channel->pedal)
        channel->held[key] = true;
    else
        end_note(number, key);
}

static void release_all(int number)
{
    for (int key = 0; key < MIDI_KEYS; key++)
        if (channels[number].open[key])
            release(number, key);
}

static void move_pedal(int number, bool down)
{
    channels[number].pedal = down;
    for (int key = 0; key < MIDI_KEYS && !down; key++)
        if (channels[number].held[key])
            end_note(number, key);
}

static void set_volume(int number)
{
    const struct channel *channel = &channels[number];

    emit(MIDI_CONTROL | number, CONTROL_VOLUME,
              channel->volume * channel->expression / FULL_VOLUME);
}

static void reset_channel(int number)
{
    move_pedal(number, false);
    channels[number].expression = FULL_VOLUME;
    set_volume(number);
    emit(MIDI_PITCHW | number, 0, 64);     /* its middle */
}

static void control(int number, int controller, int value)
{
    struct channel *channel = &channels[number];

    switch (controller) {
    case CONTROL_VOLUME:
        channel->volume = value;
        set_volume(number);
        break;
    case CONTROL_EXPRESSION:
        channel->expression = value;
        set_volume(number);
        break;
    case CONTROL_PEDAL:
        move_pedal(number, value >= 64);
        break;
    case CONTROL_RESET:
        reset_channel(number);
        break;
    case CONTROL_SOUND_OFF:
    case CONTROL_NOTES_OFF:
        release_all(number);
        break;
    case CONTROL_DATA:                  /* how far the wheel bends */
        value = MIN(value, WIDEST_BEND);
        /* fall through */
    case CONTROL_PAN:
        emit(MIDI_CONTROL | number, controller, value);
        break;
    default:
        if (controller >= CONTROL_FIRST_PARAMETER &&
            controller <= CONTROL_LAST_PARAMETER)
            emit(MIDI_CONTROL | number, controller, value);
        break;
    }
}

static void set_program(int number, int program)
{
    channels[number].program = program;
    emit(MIDI_PRGM | number, program, 0);
}

/* A key off the ends goes to the nearest octave that has it */
static int key_in_range(int key)
{
    while (key < LOWEST_KEY)
        key += 12;
    while (key > HIGHEST_KEY)
        key -= 12;
    return key;
}

static void channel_message(int status, int data1, int data2)
{
    int number = status & 15;

    switch (status & 0xf0) {
    case MIDI_NOTE_ON:
        if (data2)
            press(number, key_in_range(data1), data2);
        else
            release(number, key_in_range(data1));
        break;
    case MIDI_NOTE_OFF:
        release(number, key_in_range(data1));
        break;
    case MIDI_CONTROL:
        control(number, data1, data2);
        break;
    case MIDI_PRGM:
        set_program(number, data1);
        break;
    case MIDI_PITCHW:
        emit(status, data1, data2);
        break;
    }
}

/* ---- reading a track ---- */

static int read_byte(struct reader *reader)
{
    return reader->at < reader->end ? *reader->at++ : 0;
}

static uint32_t read_length(struct reader *reader)
{
    uint32_t value = 0;
    int byte, count = 0;

    do {
        byte = read_byte(reader);
        value = value << 7 | (byte & 0x7f);
    } while (byte & 0x80 && ++count < 4);
    return value;
}

static void read_next_tick(struct reader *reader)
{
    uint32_t delta = read_length(reader);

    if (reader->next_tick + delta < reader->next_tick)
        reader->at = reader->end;       /* it went around */
    reader->next_tick += delta;
}

static void set_tempo(const uint8_t *data)
{
    uint32_t asked = data[0] << 16 | data[1] << 8 | data[2];

    if (has_fixed_time || !asked)
        return;
    beat_time = MAX(asked, FASTEST_TEMPO);
    if (tempos)
        tempos[tempo_count] = (struct tempo_change){ now, beat_time };
    tempo_count++;
}

/* Karaoke files start a line with '/' and a paragraph with '\' */
static void add_words(const char *raw, size_t length)
{
    char piece[64];

    if (length && (*raw == '/' || *raw == '\\')) {
        add_text(midi_song.words, WORDS_BYTES, "\n");
        raw++;
        length--;
    }
    if (length && raw[0] == '@')
        return;                         /* about the file */
    clean_text(piece, sizeof(piece), raw, length, true);
    add_text(midi_song.words, WORDS_BYTES, "%s", piece);
    /* the space or line's end after a syllable */
    if (length && raw[length - 1] == ' ')
        add_text(midi_song.words, WORDS_BYTES, " ");
    else if (length && raw[length - 1] < ' ')
        add_text(midi_song.words, WORDS_BYTES, "\n");
}

static void add_remark(const struct reader *reader, int kind,
                       const char *raw, size_t length)
{
    char line[96];

    clean_text(line, sizeof(line), raw, length, false);
    if (!line[0] || line[0] == '@')
        return;
    if (kind == META_NAME && reader->is_first && !midi_song.title[0])
        rb->strlcpy(midi_song.title, line, sizeof(midi_song.title));
    add_text(midi_song.text, TEXT_BYTES, midi_song.text[0] ? "\n%s" : "%s",
             line);
}

static void meta_event(struct reader *reader)
{
    int kind = read_byte(reader);
    uint32_t length = read_length(reader);
    const uint8_t *data = reader->at;

    length = MIN(length, (uint32_t)(reader->end - data));
    reader->at += length;
    if (kind == META_END)
        reader->at = reader->end;
    else if (kind == META_TEMPO && length >= 3)
        set_tempo(data);
    else if (purpose != FIRST_TIME)
        return;                         /* the words were read then */
    else if (kind == META_LYRIC || (kind == META_TEXT && now > 0))
        add_words((const char *)data, length);
    else if (kind >= META_TEXT && kind <= META_INSTRUMENT)
        add_remark(reader, kind, (const char *)data, length);
}

static void read_message(struct reader *reader)
{
    int status = reader->status, data1, data2 = 0;

    if (reader->at < reader->end && *reader->at & 0x80)
        status = *reader->at++;
    if (status == 0xff)
        meta_event(reader);
    else if (status == 0xf0 || status == 0xf7) {
        uint32_t length = read_length(reader);

        reader->at += MIN(length, (uint32_t)(reader->end - reader->at));
    } else if (status >= 0x80 && status < 0xf0) {
        reader->status = status;
        data1 = read_byte(reader) & 0x7f;
        if ((status & 0xf0) != MIDI_PRGM && (status & 0xf0) != 0xd0)
            data2 = read_byte(reader) & 0x7f;
        channel_message(status, data1, data2);
    } else
        reader->at = reader->end;       /* no way to go on from here */
}

/* ---- all tracks together ---- */

static struct reader *earliest(void)
{
    struct reader *found = NULL;

    for (int i = 0; i < reader_count; i++) {
        struct reader *reader = &readers[i];

        if (reader->at < reader->end &&
            (!found || reader->next_tick < found->next_tick))
            found = reader;
    }
    return found;
}

/* Long silences are cut short */
static void go_on_to(uint32_t tick)
{
    uint32_t gap = tick - skipped - now;
    uint32_t longest = LONGEST_GAP * midi_song.ticks_a_beat / beat_time;

    if (gap > longest) {
        skipped += gap - longest;
        gap = longest;
    }
    now += gap;
    time_units += (uint64_t)gap * beat_time;
}

static void start_reading(void)
{
    memset(channels, 0, sizeof(channels));
    for (int i = 0; i < MIDI_CHANNELS; i++) {
        channels[i].volume = DEFAULT_VOLUME;
        channels[i].expression = FULL_VOLUME;
    }
    event_count = note_count = tempo_count = 0;
    events_taken = channels_ended = 0;
    now = skipped = last_event = last_note = 0;
    length = 0;
    time_units = 0;
    beat_time = midi_song.first_beat_time;
}

/* The next message, or a channel's last notes. false: all is read. */
static bool read_on(void)
{
    struct reader *reader = time_now() < LONGEST_SONG ? earliest() : NULL;

    if (reader) {
        go_on_to(reader->next_tick);
        read_message(reader);
        read_next_tick(reader);
        return true;
    }
    if (channels_ended == MIDI_CHANNELS)
        return false;
    release_all(channels_ended);
    move_pedal(channels_ended++, false);
    return true;
}

/* ---- the file ---- */

static uint32_t read_number(const uint8_t *data, int bytes)
{
    uint32_t value = 0;

    while (bytes--)
        value = value << 8 | *data++;
    return value;
}

/* Some files have it inside another (.rmi) or after something else */
static const uint8_t *find_header(const uint8_t *data, const uint8_t *end)
{
    for (int i = 0; i < 128 && end - data >= 14; i++, data++)
        if (!memcmp(data, "MThd", 4))
            return data;
    return NULL;
}

static void find_tracks(const uint8_t *at, const uint8_t *end)
{
    reader_count = 0;
    while (end - at >= 8 && reader_count < MOST_TRACKS) {
        uint32_t size = MIN(read_number(at + 4, 4), (uint32_t)(end - at - 8));
        bool is_track = !memcmp(at, "MTrk", 4);

        at += 8;
        if (is_track) {
            readers[reader_count] = (struct reader){
                .at = at, .end = at + size, .is_first = reader_count == 0,
            };
            read_next_tick(&readers[reader_count++]);
        }
        at += size;
    }
}

/* Ticks in a beat, or for films in a second: false if it is neither */
static bool read_division(int division)
{
    has_fixed_time = division & 0x8000;
    if (has_fixed_time)
        division = (256 - (division >> 8)) * (division & 0xff);
    midi_song.ticks_a_beat = division;
    midi_song.first_beat_time = has_fixed_time ? 1000000 : DEFAULT_TEMPO;
    return division > 0;
}

static void read_all(int new_purpose)
{
    purpose = new_purpose;
    find_tracks(file_tracks, file_end);
    start_reading();
    while (read_on())
        ;
}

static void keep_result(void)
{
    midi_song.note_count = note_count;
    midi_song.tempos = tempos;
    midi_song.tempo_count = tempo_count;
    midi_song.ticks = last_note;
    midi_song.length = length;
}

static ui_text_id read_data(const uint8_t *data)
{
    const uint8_t *header = find_header(data, file_end);

    if (!header || !read_division(read_number(header + 12, 2)))
        return TUNES_NOT_MIDI;
    data = header + 8;
    file_tracks = data + MIN(read_number(header + 4, 4),
                             (uint32_t)(file_end - data));

    tempos = NULL;
    read_all(FIRST_TIME);
    if (!note_count)
        return TUNES_NO_NOTES;
    tempos = memory_take(tempo_count * sizeof(*tempos));
    if (!tempos)
        return TUNES_TOO_LARGE;
    if (tempo_count)
        read_all(FOR_TEMPOS);
    keep_result();
    midi_file_rewind();
    return 0;
}

ui_text_id midi_file_read(const char *path)
{
    int file = rb->open(path, O_RDONLY);
    ui_text_id problem = 0;
    uint8_t *data;
    off_t size;

    memset(&midi_song, 0, sizeof(midi_song));
    midi_song.lowest_key = MIDI_KEYS - 1;
    if (file < 0)
        return TUNES_CANT_OPEN;
    size = rb->ffilesize(file);
    data = memory_take_end(MAX(size, 1));
    if (!data)
        problem = TUNES_TOO_LARGE;
    else if (rb->read(file, data, size) != size)
        problem = TUNES_CANT_READ;
    rb->close(file);
    file_end = data + size;
    return problem ? problem : read_data(data);
}

/* ---- as it is played ---- */

void midi_file_rewind(void)
{
    purpose = TO_PLAY;
    find_tracks(file_tracks, file_end);
    start_reading();
}

void midi_file_read_to(long time)
{
    while (time_now() < time &&
           event_count - events_taken <= EVENTS_AHEAD - MOST_AT_ONCE &&
           read_on())
        ;
}

bool midi_file_next_event(struct event *event)
{
    while (events_taken == event_count)
        if (!read_on())
            return false;
    *event = events[events_taken++ % EVENTS_AHEAD];
    return true;
}

const struct note *midi_file_note(int number)
{
    return &notes[number % NOTES_KEPT];
}

int midi_file_first_note(void)
{
    return MAX(note_count - NOTES_KEPT, 0);
}

int midi_file_notes_read(void)
{
    return note_count;
}
