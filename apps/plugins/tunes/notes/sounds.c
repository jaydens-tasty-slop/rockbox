/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which sounds a song is played with: those of a patch set on the card
 * (Gravis patches, listed in two text files), or those made here. */
#include "midi.h"
#include "../common/words.h"

#define SET_FOLDER      ROCKBOX_DIR "/patchset/"
#define PROGRAMS_FILE   SET_FOLDER "patchset.cfg"
#define DRUMS_FILE      SET_FOLDER "drums.cfg"
#define MOST_WAVES      256             /* waveforms[] in guspat.c */

/* Where a patch file says how many waves it has, twice */
#define HEADER_SIZE     199
#define WAVES_CLAIMED   85
#define WAVES_THERE     198

extern int curr_waveform;               /* used of waveforms[] */

bool sounds_are_only_measured;
static bool program_is_card[MIDI_PROGRAMS], drum_is_card[MIDI_KEYS];

bool sounds_are_from_card(int program)
{
    return program_is_card[program];
}

bool drum_is_from_card(int key)
{
    return drum_is_card[key];
}

bool sounds_card_has_set(void)
{
    return rb->file_exists(PROGRAMS_FILE);
}

/* ---- a patch ---- */

/* The reader trusts these */
static bool has_good_header(const char *path)
{
    unsigned char header[HEADER_SIZE];
    int file = rb->open(path, O_RDONLY);
    int size, there, claimed;

    if (file < 0)
        return false;
    size = rb->read(file, header, HEADER_SIZE);
    rb->close(file);
    if (size != HEADER_SIZE || memcmp(header, "GF1PATCH", 8))
        return false;
    there = header[WAVES_THERE];
    claimed = header[WAVES_CLAIMED] | header[WAVES_CLAIMED + 1] << 8;
    return there > 0 && there < 255 && claimed <= there &&
           curr_waveform + there <= MOST_WAVES;
}

static bool is_good_wave(const struct GWaveform *wave)
{
    bool has_loop = wave->mode & (LOOP_ENABLED | LOOP_PINGPONG |
                                  LOOP_REVERSE);

    return wave->mode & 1 &&            /* 16 bits */
           wave->numSamples > 2 && wave->numSamples < 1 << 19 &&
           wave->rootFreq > 0 && wave->sampRate > 0 &&
           (!has_loop || (wave->startLoop < wave->endLoop &&
                          wave->endLoop < wave->numSamples));
}

static struct GPatch *load_patch(const char *name)
{
    char path[MAX_PATH];
    void *mark = memory_mark();
    int waves = curr_waveform;
    struct GPatch *patch = NULL;
    bool is_good;

    rb->snprintf(path, sizeof(path), SET_FOLDER "%s.pat", name);
    if (has_good_header(path))
        patch = gusload(path);
    is_good = patch != NULL;
    for (int i = 0; is_good && i < patch->numWaves; i++)
        is_good = is_good_wave(patch->waveforms[i]);
    if (is_good)
        return patch;
    ui_log("no use: %s", path);
    memory_back_to(mark);
    curr_waveform = waves;
    return NULL;
}

/* ---- the lists ---- */

/* The second word of a line; "" if there is none */
static const char *second_word(char *line)
{
    char *word = find_character(line, ' ');

    if (!word)
        return "";
    while (*word == ' ' || *word == '\t')
        word++;
    for (char *end = word; *end; end++)
        if (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')
            *end = '\0';
    return word;
}

/* Line n is program n */
static void load_programs(void)
{
    char line[80];
    int file = rb->open(PROGRAMS_FILE, O_RDONLY);

    if (file < 0)
        return;
    for (int i = 0; i < MIDI_PROGRAMS; i++) {
        if (rb->read_line(file, line, sizeof(line)) <= 0)
            break;
        if (midi_song.program_keys[i])
            patchSet[i] = load_patch(second_word(line));
        program_is_card[i] = patchSet[i] != NULL;
    }
    rb->close(file);
}

/* A line has the key and the name */
static void load_drums(void)
{
    char line[80];
    int file = rb->open(DRUMS_FILE, O_RDONLY);

    if (file < 0)
        return;
    while (rb->read_line(file, line, sizeof(line)) > 0) {
        int key = rb->atoi(line);

        if (key <= 0 || key >= MIDI_KEYS || !midi_song.drum_keys[key] ||
            drumSet[key])
            continue;
        drumSet[key] = load_patch(second_word(line));
        drum_is_card[key] = drumSet[key] != NULL;
    }
    rb->close(file);
}

static void forget_all(void)
{
    curr_waveform = 0;
    memset(patchSet, 0, sizeof(patchSet));
    memset(drumSet, 0, sizeof(drumSet));
    memset(program_is_card, 0, sizeof(program_is_card));
    memset(drum_is_card, 0, sizeof(drum_is_card));
}

static bool load_from_card(void)
{
    forget_all();
    load_programs();
    load_drums();
    return drums_make(0) && instruments_make(0);
}

static bool make_all(int thrift)
{
    forget_all();
    return drums_make(thrift) && instruments_make(thrift);
}

static bool has_room_for(int thrift)
{
    void *mark = memory_mark();
    bool has_room;

    sounds_are_only_measured = true;
    has_room = make_all(thrift);
    sounds_are_only_measured = false;
    memory_back_to(mark);
    return has_room;
}

/* The card's are the largest; then with fewer and fewer waves */
bool sounds_load(bool use_card)
{
    void *mark = memory_mark();

    if (use_card && sounds_card_has_set()) {
        if (load_from_card())
            return true;
        memory_back_to(mark);
    }
    for (int thrift = 0; thrift <= MOST_THRIFT; thrift++)
        if (has_room_for(thrift)) {
            ui_log("thrift %d", thrift);
            return make_all(thrift);
        }
    return false;
}
