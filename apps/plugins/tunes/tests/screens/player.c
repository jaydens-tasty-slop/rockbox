/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "player.h"
#include <setjmp.h>
#include <strings.h>
#include "../../common/app.h"
#include "../../common/player.h"
#include "../../../lib/ui/ui_saved.h"

#define RATE            44100
#define FRAMES_A_TICK   (RATE / HZ)
#define ROWS_A_SECOND   8

/* ---- the songs, and a format that plays silence ---- */

static const struct test_song *songs, *present;
static int64_t frames_made;

static const struct test_song *find_song(const char *path)
{
    for (const struct test_song *song = songs; song->name; song++)
        if (!strcmp(path + 1, song->name))
            return song;
    return NULL;
}

static ui_text_id open_song(const char *path, struct song *song)
{
    present = find_song(path);
    frames_made = 0;
    if (!present->seconds)
        return TUNES_NOT_MODULE;
    snprintf(song->title, sizeof(song->title), "%s", present->name);
    song->length = present->seconds * 1000;
    song->channels = present->channels;
    return 0;
}

static int render(int16_t *sound, int frames)
{
    int64_t left = (int64_t)present->seconds * RATE - frames_made;

    frames = MIN(frames, left);
    memset(sound, 0, frames * 2 * sizeof(*sound));
    frames_made += frames;
    return frames;
}

static void observe(struct moment *moment)
{
    memset(moment, 0, sizeof(*moment));
    moment->time = frames_made * 1000 / RATE;
    moment->row = moment->time * ROWS_A_SECOND / 1000;
}

static void seek(long time)
{
    frames_made = (int64_t)time * RATE / 1000;
}

static bool start_format(void *memory, size_t size, int rate)
{
    (void)memory, (void)size, (void)rate;
    return true;
}

static bool apply_options(const uint8_t *values)
{
    (void)values;
    return false;
}

static void name_channel(int channel, char *name, size_t size)
{
    snprintf(name, size, "%d", channel + 1);
}

static void draw_view(struct rect area, const struct channel_strip *strip,
                      const struct moment *moment)
{
    (void)area, (void)strip;
    screen.row = moment->row;
}

static bool view_changed(const struct moment *before, const struct moment *now)
{
    return before->row != now->row;
}

static void do_nothing(void) {}
static void set_loop(bool loops) { (void)loops; }
static void mute(int channel, bool muted) { (void)channel, (void)muted; }
static bool use_less(void) { return false; }

static const char *const extensions[] = { "song", NULL };
static const uint8_t no_options[1];
static const struct format silence = {
    .name = "Silence", .title = TUNES_MIDI_NAME,
    .choose_file = TUNES_CHOOSE_MIDI, .settings_file = "/set",
    .extensions = extensions, .option_defaults = no_options,
    .apply_options = apply_options,
    .start = start_format, .stop = do_nothing, .open = open_song,
    .close = do_nothing, .render = render, .observe = observe, .seek = seek,
    .set_loop = set_loop, .mute = mute, .use_less = use_less,
    .channel_name = name_channel, .cell_sample = "C-5", .strip_on_top = true,
    .draw_view = draw_view, .view_changed = view_changed,
};

/* ---- the screen ---- */

struct ui_colors ui_colors;
struct ui_metrics ui_metrics = {
    .margin = 8, .gap = 6, .header = 44, .button = 50, .target = 44,
    .text = 20,
};
struct screen screen;

static const struct ui_app *app;
static const struct ui_screen *current;
static bool is_changed;
static int wrong_pictures;

static bool is_wrong_picture(void)
{
    return player_has_song() &&
           screen.row > present->seconds * ROWS_A_SECOND;
}

static void draw_if_changed(void)
{
    if (!is_changed)
        return;
    is_changed = false;
    current->draw();
    wrong_pictures += is_wrong_picture();
}

void ui_draw_now(void) { draw_if_changed(); }
void ui_redraw(void) { is_changed = true; }
void ui_redraw_rect(struct rect r) { (void)r; is_changed = true; }

void ui_header(struct rect *area, const char *title, bool menu)
{
    (void)menu;
    rect_cut_top(area, ui_metrics.header);
    snprintf(screen.title, sizeof(screen.title), "%s", title);
}

/* Only times have a colon: the present one is at the left */
void ui_text(struct rect r, const char *text, ui_color color,
             enum ui_align align)
{
    char *time = align == UI_LEFT ? screen.time : screen.length;

    (void)r, (void)color;
    if (strchr(text, ':'))
        snprintf(time, sizeof(screen.time), "%s", text);
}

void ui_icon_button(struct rect r, enum ui_icon icon,
                    enum ui_button_style style, int id)
{
    (void)r, (void)id;
    if (style == UI_PRIMARY)
        screen.says_playing = icon == UI_ICON_PAUSE;
}

struct rect ui_screen_area(void)
{
    return (struct rect){ 8, 0, LCD_WIDTH - 16, LCD_HEIGHT };
}

int ui_text_width(const char *text) { return 9 * strlen(text); }
bool ui_visible(struct rect r) { return !rect_is_empty(r); }
struct rect ui_clip(struct rect r) { return r; }
void ui_clip_restore(struct rect previous) { (void)previous; }
void ui_fill(struct rect r, ui_color color) { (void)r, (void)color; }
void ui_target(struct rect r, int id) { (void)r, (void)id; }
bool ui_is_pressed(int id) { (void)id; return false; }
bool ui_is_focused(int id) { (void)id; return false; }
int ui_focus(void) { return 0; }
void ui_set_focus(int id) { (void)id; }
void ui_toast(const char *text) { (void)text; }
void ui_splash(int ticks, const char *text) { (void)ticks, (void)text; }
void ui_push(const struct ui_screen *pushed) { (void)pushed; }
int ui_app_menu(const struct ui_app_menu *menu) { (void)menu; return -1; }

void ui_icon(struct rect r, enum ui_icon icon, ui_color color)
{
    (void)r, (void)icon, (void)color;
}

void ui_outline_round(struct rect r, int radius, int thickness, ui_color color)
{
    (void)r, (void)radius, (void)thickness, (void)color;
}

ui_color ui_mix(ui_color from, ui_color to, int percent)
{
    (void)to, (void)percent;
    return from;
}

void ui_message(struct rect r, enum ui_icon icon, const char *title,
                const char *detail)
{
    (void)r, (void)icon, (void)title, (void)detail;
}

void ui_slider(struct rect r, struct ui_slider *slider)
{
    (void)r, (void)slider;
}

bool ui_slider_event(struct ui_slider *slider, const struct ui_event *event)
{
    (void)slider, (void)event;
    return false;
}

const struct ui_screen channels_screen, files_screen, pages_screen,
                       settings_screen;

/* ---- the sound's thread runs until it sleeps ---- */

static void (*thread)(void);
static jmp_buf asleep;

static unsigned create_thread(void (*run)(void), void *stack, size_t size,
                              unsigned flags, const char *name)
{
    (void)stack, (void)size, (void)flags, (void)name;
    thread = run;
    return 1;
}

static void sleep_thread(int ticks)
{
    (void)ticks;
    longjmp(asleep, 1);
}

static void run_thread(void)
{
    if (!setjmp(asleep))
        thread();
}

static void wait_for_thread(unsigned id)
{
    (void)id;
    thread();
}

/* ---- the mixer ---- */

static pcm_play_callback_type get_more;
static size_t bytes_waiting;
static bool is_paused;

static void take_more(void)
{
    const void *sound = NULL;

    get_more(&sound, &bytes_waiting);
    if (!bytes_waiting)
        get_more = NULL;
}

static void mixer_play(int channel, const struct mixer_play_cbs *callbacks,
                       const void *start, size_t size)
{
    (void)channel, (void)start, (void)size;
    get_more = callbacks->get_more;
    is_paused = false;
    take_more();
}

static void mixer_pause(int channel, bool play)
{
    (void)channel;
    is_paused = !play;
}

static void mixer_stop(int channel)
{
    (void)channel;
    get_more = NULL;
    bytes_waiting = 0;
}

static size_t mixer_waiting(int channel)
{
    (void)channel;
    return bytes_waiting;
}

static void hear_a_tick(void)
{
    size_t left = FRAMES_A_TICK * 2 * sizeof(int16_t);

    while (get_more && !is_paused && left) {
        size_t heard = MIN(left, bytes_waiting);

        left -= heard;
        bytes_waiting -= heard;
        if (!bytes_waiting)
            take_more();
    }
}

/* ---- the card ---- */

static int open_nothing(const char *path, int flags, ...)
{
    (void)path, (void)flags;
    return -1;
}

static int close_nothing(int file) { (void)file; return 0; }

static ssize_t read_nothing(int file, void *data, size_t size)
{
    (void)file, (void)data, (void)size;
    return 0;
}

static ssize_t write_nothing(int file, const void *data, size_t size)
{
    (void)file, (void)data;
    return size;
}

bool ui_saved_load_settings(struct ui_saved *saved)
{
    (void)saved;
    return false;
}

void ui_saved_store_settings(struct ui_saved *saved) { (void)saved; }
void ui_saved_is_unchanged(struct ui_saved *saved) { (void)saved; }

static bool file_exists(const char *path) { return find_song(path) != NULL; }

static DIR *open_folder(const char *path)
{
    static DIR folder;

    (void)path;
    folder.next = 0;
    return &folder;
}

static struct dirent *read_folder(DIR *folder)
{
    static struct dirent entry;
    const char *name = songs[folder->next].name;

    if (!name)
        return NULL;
    folder->next++;
    snprintf(entry.d_name, sizeof(entry.d_name), "%s", name);
    return &entry;
}

static int close_folder(DIR *folder) { (void)folder; return 0; }

static struct dirinfo get_info(DIR *folder, struct dirent *entry)
{
    (void)folder, (void)entry;
    return (struct dirinfo){ 0 };
}

/* ---- the rest ---- */

static long now;
static bool is_lit;
static struct user_settings status;

static size_t copy_text(char *to, const char *from, size_t size)
{
    return snprintf(to, size, "%s", from);
}

static char *find_last(const char *text, int c)
{
    return (char *)strrchr(text, c);
}

static void *get_audio_buffer(size_t *size)
{
    static char memory[100000];

    *size = sizeof(memory);
    return memory;
}

static int return_0(void) { return 0; }
static unsigned get_rate(void) { return RATE; }
static void fade(bool fades, bool in) { (void)fades, (void)in; }
static int volume_of(int setting, int value) { (void)setting; return value; }
static const char *unit_of(int setting) { (void)setting; return "dB"; }
static bool is_backlight_on(bool ignore) { (void)ignore; return is_lit; }
static bool say_yes(const char *question) { (void)question; return true; }
static void splash(int ticks, const char *text) { (void)ticks, (void)text; }

static const struct plugin_api api = {
    .current_tick = &now, .global_status = &status,
    .global_settings = &status,
    .open = open_nothing, .close = close_nothing, .read = read_nothing,
    .write = write_nothing, .file_exists = file_exists,
    .opendir = open_folder, .readdir = read_folder, .closedir = close_folder,
    .dir_get_info = get_info,
    .snprintf = snprintf, .strlen = strlen, .strlcpy = copy_text,
    .strrchr = find_last, .strcmp = strcmp, .strcasecmp = strcasecmp,
    .rand = rand, .srand = srand, .qsort = qsort,
    .create_thread = create_thread, .thread_wait = wait_for_thread,
    .yield = do_nothing, .sleep = sleep_thread,
    .audio_status = return_0, .audio_stop = do_nothing,
    .talk_force_shutup = do_nothing,
    .plugin_get_audio_buffer = get_audio_buffer, .pcmbuf_fade = fade,
    .mixer_get_frequency = get_rate, .mixer_channel_play_data = mixer_play,
    .mixer_channel_play_pause = mixer_pause, .mixer_channel_stop = mixer_stop,
    .mixer_channel_get_bytes_waiting = mixer_waiting,
    .sound_val2phys = volume_of, .sound_unit = unit_of,
    .is_backlight_on = is_backlight_on, .reset_poweroff_timer = do_nothing,
    .yesno_pop_confirm = say_yes, .splash = splash,
};
const struct plugin_api *rb = &api;

/* ---- what the test does ---- */

static void (*test)(void);

static void pass_a_tick(void)
{
    now++;
    run_thread();
    hear_a_tick();
    if (now % (HZ / app->poll_hz) == 0)
        app->poll();
    if (now % (HZ / current->tick_hz) == 0)
        current->tick();
    draw_if_changed();
}

void player_wait(double seconds)
{
    for (int ticks = seconds * HZ; ticks > 0; ticks--)
        pass_a_tick();
}

void player_light(bool on)
{
    is_lit = on;
}

void player_tap(int target)
{
    const struct ui_event event = { .type = UI_ACTIVATE, .target = target };

    is_lit = true;
    current->event(&event);
    ui_redraw();
    draw_if_changed();
}

void player_forget_pictures(void)
{
    wrong_pictures = 0;
}

int player_wrong_pictures(void)
{
    return wrong_pictures;
}

enum plugin_status ui_run(const struct ui_app *the_app)
{
    app = the_app;
    current = app->first;
    current->enter();
    ui_redraw();
    test();
    app->leave(PLUGIN_OK);
    return PLUGIN_OK;
}

void player_run(const struct test_song *the_songs, void (*the_test)(void))
{
    char path[MAX_PATH];

    songs = the_songs;
    test = the_test;
    is_lit = true;
    memset(&screen, 0, sizeof(screen));
    snprintf(path, sizeof(path), "/%s", songs[0].name);
    tunes_run(&silence, NULL, path);
}
