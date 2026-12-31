/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Module Player: .mod, .xm, .s3m, .it and others, through libmikmod. */
#include "module.h"
#define TEXTS_FOR_mikmod
#include "plugintexts/tunes_english.h"
#include <tlsf.h>
#include "lib/configfile.h"

#define PCM_FRAME       4               /* bytes */
#define MOST_VOICES     64
#define FINE_CHANNELS   4               /* more take too much of the CPU */

enum {
    OPTION_SMOOTH, OPTION_STEREO, OPTION_ECHO, OPTION_SWAP, OPTION_SURROUND,
    OPTION_FINE, OPTION_COUNT
};

MODULE *module;

static uint8_t values[OPTION_COUNT];
static void *pool;
static bool is_library_ready;
static bool is_mixer_fine;              /* of the library as it is now */
static bool fine_is_too_slow, reopening_wanted;
static bool loops;
static int last_position, last_row;
static UWORD own_flags;                 /* the module's, as it was loaded */

/* ---- options ---- */

static const ui_text_id off_on[] = { TUNES_CELL_OFF, TUNES_CELL_ON };
static const ui_text_id stereo_names[] = {
    LANG_CHANNEL_MONO, TUNES_STEREO_NARROW, TUNES_STEREO_MEDIUM,
    TUNES_STEREO_WIDE, TUNES_STEREO_FULL,
};
static const uint8_t stereo_widths[] = { 0, 32, 64, 96, 128 };
static const ui_text_id echo_names[] = {
    TUNES_CELL_OFF, TUNES_ECHO_LITTLE, TUNES_ECHO_MEDIUM, TUNES_ECHO_LOT,
};
static const uint8_t echo_depths[] = { 0, 3, 7, 12 };
static const ui_text_id fine_names[] = { TUNES_CELL_OFF, TUNES_FINE_CHANNELS };

static const struct format_option option_table[OPTION_COUNT] = {
    [OPTION_SMOOTH] = { TUNES_SMOOTH, off_on, 2 },
    [OPTION_STEREO] = { LANG_CHANNEL_STEREO, stereo_names,
                        ARRAYLEN(stereo_names) },
    [OPTION_ECHO] = { TUNES_ECHO, echo_names, ARRAYLEN(echo_names) },
    [OPTION_SWAP] = { TUNES_SWAP, off_on, 2 },
    [OPTION_SURROUND] = { TUNES_SURROUND, off_on, 2 },
    [OPTION_FINE] = { TUNES_FINE, fine_names, 2 },
};

static const uint8_t option_defaults[OPTION_COUNT] = {
    [OPTION_SMOOTH] = 1, [OPTION_STEREO] = 4, [OPTION_SURROUND] = 1,
};

/* The step that comes nearest to a value */
static int nearest(const uint8_t *steps, int count, int value)
{
    int best = 0;

    for (int i = 1; i < count; i++)
        if (abs(steps[i] - value) < abs(steps[best] - value))
            best = i;
    return best;
}

/* mikmod.cfg, which the player before this one wrote */
static void import_options(uint8_t *new_values)
{
    static int stereo = 128, echo;
    static bool smooth, swap, surround = true, fine;
    static const struct configdata old_file[] = {
        { TYPE_INT, 0, 128, { .int_p = &stereo }, "Panning Separation", NULL },
        { TYPE_INT, 0, 15, { .int_p = &echo }, "Reverberation", NULL },
        { TYPE_BOOL, 0, 1, { .bool_p = &smooth }, "Interpolation", NULL },
        { TYPE_BOOL, 0, 1, { .bool_p = &swap }, "Reverse Channels", NULL },
        { TYPE_BOOL, 0, 1, { .bool_p = &surround }, "Surround", NULL },
        { TYPE_BOOL, 0, 1, { .bool_p = &fine }, "HQ Mixer", NULL },
    };

    if (configfile_load("mikmod.cfg", old_file, ARRAYLEN(old_file), 1) != 0)
        return;
    new_values[OPTION_SMOOTH] = smooth;
    new_values[OPTION_STEREO] = nearest(stereo_widths,
                                        ARRAYLEN(stereo_widths), stereo);
    new_values[OPTION_ECHO] = nearest(echo_depths, ARRAYLEN(echo_depths),
                                      echo);
    new_values[OPTION_SWAP] = swap;
    new_values[OPTION_SURROUND] = surround;
    new_values[OPTION_FINE] = fine;
}

static void set_flag(int flag, bool on)
{
    md_mode = on ? md_mode | flag : md_mode & ~flag;
}

static void set_mode(void)
{
    md_mode = DMODE_STEREO | DMODE_16BITS | DMODE_SOFT_MUSIC |
              DMODE_SOFT_SNDFX;
    set_flag(DMODE_INTERP, values[OPTION_SMOOTH]);
    set_flag(DMODE_REVERSE, values[OPTION_SWAP]);
    set_flag(DMODE_SURROUND, values[OPTION_SURROUND]);
    set_flag(DMODE_HQMIXER, is_mixer_fine);
    md_pansep = stereo_widths[values[OPTION_STEREO]];
    md_reverb = echo_depths[values[OPTION_ECHO]];
}

/* The mixer is chosen as a song is opened; the rest is heard at once */
static bool apply_options(const uint8_t *new_values)
{
    bool other_mixer = values[OPTION_FINE] != new_values[OPTION_FINE];

    memcpy(values, new_values, sizeof(values));
    fine_is_too_slow = false;
    set_mode();
    return other_mixer && module && module->numchn <= FINE_CHANNELS;
}

static bool use_less(void)
{
    if (md_reverb)
        md_reverb = 0;
    else if (md_mode & DMODE_INTERP && !is_mixer_fine)
        set_flag(DMODE_INTERP, false);
    else if (is_mixer_fine && !fine_is_too_slow)
        fine_is_too_slow = reopening_wanted = true;
    else
        return false;
    return true;
}

static bool wants_reopening(void)
{
    bool wanted = reopening_wanted;

    reopening_wanted = false;
    return wanted;
}

/* ---- the library ---- */

static void library_stop(void)
{
    if (is_library_ready)
        MikMod_Exit();
    is_library_ready = false;
}

/* Its mixer can only be chosen here */
static bool library_start(bool fine)
{
    if (is_library_ready && is_mixer_fine == fine) {
        set_mode();
        return true;
    }
    library_stop();
    is_mixer_fine = fine;
    set_mode();
    is_library_ready = MikMod_Init("") == 0;
    return is_library_ready;
}

static bool start(void *memory, size_t size, int rate)
{
    pool = memory;
    /* what is left of an earlier run must not look like a pool in use */
    memset(pool, 0, sizeof(size_t));
    init_memory_pool(size, pool);
    md_mixfreq = rate;
    MikMod_RegisterDriver(&drv_nos);
    MikMod_RegisterAllLoaders();
    return true;
}

static void stop(void)
{
    library_stop();
    destroy_memory_pool(pool);
}

/* ---- the song ---- */

UBYTE *module_track(int position, int channel)
{
    int track;

    if (!module_rows(position) || channel >= module->numchn)
        return NULL;
    track = module->patterns[module->positions[position] * module->numchn +
                             channel];
    return track < module->numtrk ? module->tracks[track] : NULL;
}

int module_rows(int position)
{
    if (position < 0 || position >= module->numpos ||
        module->positions[position] >= module->numpat)
        return 0;
    return module->pattrows[module->positions[position]];
}

static ui_text_id load_error(void)
{
    switch (MikMod_errno) {
    case MMERR_OUT_OF_MEMORY:
    case MMERR_SAMPLE_TOO_BIG:
    case MMERR_OUT_OF_HANDLES:
        return TUNES_TOO_LARGE;
    case MMERR_OPENING_FILE:
        return TUNES_CANT_OPEN;
    default:
        return TUNES_NOT_MODULE;
    }
}

static bool wants_fine_mixer(void)
{
    return values[OPTION_FINE] && !fine_is_too_slow &&
           module->numchn <= FINE_CHANNELS;
}

/* As Player_Load(), which takes the file descriptor 0 for none */
static MODULE *read_module(const char *path)
{
    int file = rb->open(path, O_RDONLY);
    MREADER *reader;
    MODULE *loaded = NULL;

    if (file < 0) {
        MikMod_errno = MMERR_OPENING_FILE;
        return NULL;
    }
    reader = _mm_new_file_reader(file);
    if (reader) {
        loaded = Player_LoadGeneric(reader, MOST_VOICES, 0);
        _mm_delete_file_reader(reader);
    }
    rb->close(file);
    return loaded;
}

/* false: MikMod_errno says why */
static bool load(const char *path, bool fine)
{
    if (library_start(fine))
        module = read_module(path);
    return module != NULL;
}

static void close_song(void)
{
    if (!module)
        return;
    Player_Stop();
    Player_Free(module);
    module = NULL;
}

/* How many channels there are is known once the file is loaded, so for the
 * fine mixer it is loaded twice */
static bool load_with_its_mixer(const char *path)
{
    if (!load(path, false))
        return false;
    if (!wants_fine_mixer())
        return true;
    close_song();
    return load(path, true) || load(path, false);
}

/* Without NOWRAP a song that jumps to where it is goes on for ever */
static void set_loop(bool song_loops)
{
    loops = song_loops;
    if (!module)
        return;
    module->loop = module->wrap = loops;
    module->flags = loops ? own_flags : own_flags | UF_NOWRAP;
}

static void describe(const char *path, struct song *song)
{
    char type[24];

    clean_text(song->title, sizeof(song->title),
               module->songname ? module->songname : "", TITLE_SIZE, false);
    if (!song->title[0])
        path_title(song->title, sizeof(song->title), path);
    clean_text(type, sizeof(type), module->modtype ? module->modtype : "",
               sizeof(type), false);
    rb->snprintf(song->kind, sizeof(song->kind), "%d channels, %s",
                 module->numchn, type);
    song->channels = MIN(module->numchn, MAX_CHANNELS);
    song->length = timing_length();
}

static ui_text_id open_song(const char *path, struct song *song)
{
    MikMod_errno = 0;
    if (!load_with_its_mixer(path))
        return load_error();
    Player_Start(module);
    if (!MikMod_Active()) {             /* no memory for its echo */
        close_song();
        return load_error();
    }
    own_flags = module->flags;
    set_loop(loops);
    timing_measure();
    last_position = last_row = 0;
    describe(path, song);
    ui_log("mixer %s", is_mixer_fine ? "fine" : "plain");
    return 0;
}

/* ---- sound ---- */

static int render(int16_t *sound, int frames)
{
    if (!Player_Active())
        return 0;
    return VC_WriteBytes((SBYTE *)sound, frames * PCM_FRAME) / PCM_FRAME;
}

static void set_clock(int position)
{
    long start = timing_start(position);

    if (start >= 0)
        module->sngtime = (ULONG)start * 128 / 125;     /* ms to 1/1024 s */
}

static long clock_time(void)
{
    return module->sngtime * 125 / 128;
}

/* It went back to repeat. Within a position a loop does so too, but not at
 * the song's end. */
static bool has_started_over(int position, int row)
{
    return position < last_position ||
           (position == last_position && row < last_row &&
            clock_time() >= timing_length() - 100);
}

static int channel_level(int channel)
{
    int voice = Player_GetChannelVoice(channel);
    unsigned swing;

    if (module->control[channel].muted || voice < 0 || voice >= md_sngchn)
        return 0;
    /* the wave from its lowest to its highest, by the voice's volume */
    swing = Voice_RealVolume(voice) >> 8;
    return MIN(swing * Voice_GetVolume(voice) >> 7, FULL_LEVEL);
}

static void observe(struct moment *moment)
{
    int position = MAX(module->sngpos, 0);

    if (has_started_over(position, module->patpos))
        set_clock(position);
    last_position = position;
    last_row = module->patpos;
    moment->time = clock_time();
    moment->position = position;
    moment->row = module->patpos;
    for (int i = 0; i < MIN(module->numchn, MAX_CHANNELS); i++)
        moment->levels[i] = channel_level(i);
}

/* To the start of the position that is played at that time */
static void seek(long time)
{
    int position = timing_position_at(time);

    Player_SetPosition(position);
    module->patpos = 0;
    last_position = position;
    last_row = 0;
    set_clock(position);
}

static void mute(int channel, bool muted)
{
    module->control[channel].muted = muted;
}

/* ---- the screens ---- */

static void channel_name(int channel, char *name, size_t size)
{
    rb->snprintf(name, size, "%d", channel + 1);
}

static void channel_detail(int channel, char *name, size_t size)
{
    rb->snprintf(name, size, ui_tr(TUNES_CHANNEL), channel + 1);
}

static bool pattern_changed(const struct moment *before,
                            const struct moment *now)
{
    return before->row != now->row || before->position != now->position;
}

static const char *const extensions[] = {
    "669", "amf", "asy", "dsm", "far", "gdm", "imf", "it", "m15", "med",
    "mod", "mtm", "okt", "s3m", "stm", "stx", "ult", "uni", "umx", "xm", NULL
};

enum plugin_status plugin_start(const void *parameter)
{
    static struct format format = {
        .name = "Module Player", .title = TUNES_MODULE_NAME,
        .choose_file = TUNES_CHOOSE_MODULE, .about = TUNES_FIRST_OWN,
        .settings_file = PLUGIN_DATA_DIR "/module_player.dat",
        .extensions = extensions,
        .options = option_table, .option_count = OPTION_COUNT,
        .option_defaults = option_defaults,
        .import_options = import_options, .apply_options = apply_options,
        .start = start, .stop = stop, .open = open_song, .close = close_song,
        .render = render, .observe = observe, .seek = seek,
        .set_loop = set_loop, .mute = mute, .use_less = use_less,
        .wants_reopening = wants_reopening,
        .channel_name = channel_name, .channel_detail = channel_detail,
        .strip_on_top = true, .muted_says_off = true,
        .cell_sample = "G#4", .indent_sample = "00",
        .draw_view = pattern_draw, .view_changed = pattern_changed,
        .pages = module_pages,
    };

    format.page_count = module_page_count;
    return tunes_run(&format, &tunes_texts, parameter);
}
