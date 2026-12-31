/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Starting and leaving, saved games, and what the games call for. */
#include "touch.h"
#include "memory.h"
#include "stack.h"
#include "surface.h"
#include "lib/helper.h"
#include "lib/ui/ui_files.h"
#include "lib/ui/ui_internal.h"         /* ui_dark_exit() */

midend *puzzle;
bool have_puzzle;

extern char *giant_buffer;      /* memory.c: the heap */
static int thread = -1;         /* where the puzzle runs, for a larger stack */

/* ---- what the games call for ---- */

void fatal(const char *format, ...)
{
    char text[200];
    va_list arguments;

    va_start(arguments, format);
    rb->vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    ui_splash(HZ * 3, text);
    if (rb->thread_self() == (unsigned)thread)
        rb->thread_exit();
    exit(PLUGIN_ERROR);
}

static enum plugin_status result = PLUGIN_ERROR;

void get_random_seed(void **seed, int *size)
{
    long *number = snew(long);

    *number = rb->rand();
    *seed = number;
    *size = sizeof(*number);
}

void activate_timer(frontend *fe)
{
    (void)fe;
    set_game_clock(true);
}

void deactivate_timer(frontend *fe)
{
    (void)fe;
    set_game_clock(false);
}

/* ---- files ---- */

/* What uses a file may run out of memory, and doesn't come back */
static int open_file = -1;
static bool is_writing;

static bool saved_is_unread;    /* the saved puzzle may be whole, on the card:
                                 * nothing is written over it */
static bool may_speak = true;

static void close_file(void)
{
    if (open_file >= 0)
        rb->close(open_file);
    open_file = -1;
    if (is_writing)
        ui_file_finish(false);
    is_writing = false;
}

/* The music plays on instead. What was saved stays. */
void leave_quietly(void)
{
    close_file();
    result = PLUGIN_OK;
    rb->thread_exit();
}

static bool read_failed;

static bool read_file(void *file, void *data, int length)
{
    int count = rb->read((intptr_t)file, data, length);

    read_failed |= count < 0;
    return count == length;
}

static void write_file(void *file, const void *data, int length)
{
    (void)file;
    ui_file_write(data, length);
}

/* The same names as on the players with keys. The games without a manual
 * once shared "sgt-(null).sav"; now they have one each. */
static void file_name(char *path, const char *ending)
{
    char name[24];
    const char *topic = thegame.htmlhelp_topic;

    rb->strlcpy(name, topic ? topic : thegame.name, sizeof(name));
    if (!topic)
        name[0] |= 0x20;          /* the topics have no capitals */
    rb->snprintf(path, MAX_PATH, "%s/sgt-%s.%s", PLUGIN_GAMES_DATA_DIR, name,
                 ending);
}

/* false: it may not be saved */
static bool write_with(const char *ending,
                       void (*serialise)(midend *me,
                                         void (*write)(void *, const void *,
                                                       int), void *file))
{
    static char path[MAX_PATH];
    bool is_saved;

    file_name(path, ending);
    if (!ui_file_recover(path) || !ui_file_begin(path))
        return false;
    is_writing = true;
    serialise(puzzle, write_file, NULL);
    is_saved = ui_file_finish(true) == UI_FILE_SAVED;
    is_writing = false;
    return is_saved;
}

void save_puzzle(void)
{
    if (have_puzzle && !saved_is_unread &&
        !write_with("sav", midend_serialise) && may_speak)
        ui_splash(HZ * 2, ui_tr(PUZZLES_MAY_NOT_BE_SAVED));
    write_with("prefs", midend_save_prefs);
}

static int is_for_another_game(int file)
{
    char *name = NULL;
    bool another;

    identify_game(&name, read_file, (void *)(intptr_t)file);
    another = !name || strcmp(name, thegame.name);
    sfree(name);
    rb->lseek(file, 0, SEEK_SET);
    return another;
}

static bool load_from(const char *path)
{
    bool loaded;

    read_failed = !ui_file_recover(path);
    open_file = rb->open(path, O_RDONLY);
    if (open_file < 0) {
        saved_is_unread = read_failed || !ui_file_is_missing(path);
        return false;
    }
    loaded = !is_for_another_game(open_file) &&
             !midend_deserialise(puzzle, read_file,
                                 (void *)(intptr_t)open_file);
    close_file();
    saved_is_unread = !loaded && read_failed;
    return loaded;
}

static void load_puzzle(void)
{
    char path[MAX_PATH];

    file_name(path, "sav");
    have_puzzle = load_from(path);
    if (!have_puzzle && !saved_is_unread && !thegame.htmlhelp_topic) {
        rb->snprintf(path, sizeof(path), "%s/sgt-(null).sav",
                     PLUGIN_GAMES_DATA_DIR);
        have_puzzle = load_from(path);
    }
    if (saved_is_unread)
        ui_splash(HZ * 4, ui_tr(PUZZLES_UNREAD));
}

static void load_preferences(void)
{
    char path[MAX_PATH];

    file_name(path, "prefs");
    open_file = rb->open(path, O_RDONLY);
    if (open_file < 0)
        return;
    midend_load_prefs(puzzle, read_file, (void *)(intptr_t)open_file);
    close_file();
}

/* ---- when memory runs out ----
 *
 * with_memory() jumps out of whatever a game was doing. Then nothing in the
 * heap is of use: it is emptied, and all begins again from the saved puzzle. */

#define TRIES 3                 /* some puzzles need much more than others */
#define RESERVE 1024            /* what saving allocates */

static void *reserve;

bool free_some_memory(void)
{
    return puzzle && midend_free_memory(puzzle);
}

static void get_kind(char kind[KIND_LENGTH])
{
    game_params *params = midend_get_params(puzzle);
    char *text = thegame.encode_params(params, true);

    rb->strlcpy(kind, text, KIND_LENGTH);
    sfree(text);
    thegame.free_params(params);
}

static void set_kind(const char *kind)
{
    game_params *params = thegame.default_params();

    thegame.decode_params(params, kind);
    midend_set_params(puzzle, params);
    thegame.free_params(params);
}

/* `kind`: NULL for the game's usual one */
static void start_again(const char *kind)
{
    close_file();
    set_game_clock(false);
    have_puzzle = false;
    puzzle = NULL;
    palette = NULL;
    heap_clear();
    surface_new_heap();
    reserve = smalloc(RESERVE);
    puzzle = midend_new(NULL, &thegame, &screen_drawing, NULL);
    load_preferences();
    if (kind)
        set_kind(kind);
}

static void load_and_show(void)
{
    load_puzzle();
    if (have_puzzle) {
        board_screen_changed();
        midend_get_presets(puzzle, NULL);       /* made once, then kept */
        leave_memory_for_menus();
    }
}

static void back_to_saved_puzzle(void)
{
    start_again(NULL);
    if (!with_memory(load_and_show)) {
        if (music_refused)
            leave_quietly();
        start_again(NULL);
        ui_splash(HZ * 2, ui_tr(PUZZLES_NO_MEMORY_FOR_SAVED));
    }
    music_refused = false;      /* what comes next may ask again */
}

static void make_puzzle(void)
{
    midend_new_game(puzzle);
    have_puzzle = true;
    board_screen_changed();
    midend_get_presets(puzzle, NULL);
    leave_memory_for_menus();
}

/* What stopped it must not do more: wait until it is let go */
static void wait_for_release(void)
{
    while (rb->button_status() != BUTTON_NONE)
        rb->sleep(1);
    rb->sleep(HZ / 20);         /* the release is queued a little later */
}

/* A few steps take long: Mines makes its puzzle at the first tap */
static long step_began;
static bool step_is_long;

static bool long_step_stop_asked(void)
{
    if (!step_is_long) {
        if (TIME_BEFORE(*rb->current_tick, step_began + HZ / 2) ||
            is_drawing())
            return false;
        step_is_long = true;
        ui_say_now(ui_tr(PUZZLES_MAKING));
        board_screen_busy(ui_tr(PUZZLES_MAKING));
        ui_boost_cpu(true);
    }
    return board_screen_stop_asked();
}

bool play(void (*step)(void))
{
    enum work_end end;

    step_began = *rb->current_tick;
    step_is_long = false;
    end = with_memory_until(step, long_step_stop_asked);
    if (step_is_long) {
        ui_boost_cpu(false);
        board_screen_busy(NULL);
        ui_redraw();
        if (end == WORK_STOPPED)
            wait_for_release();
        else
            ui_forget_presses();
    }
    if (end == WORK_DONE)
        return true;
    /* the game is as it was before the step, and can be saved */
    sfree(reserve);
    with_memory(save_puzzle);
    back_to_saved_puzzle();
    if (end == WORK_STOPPED)
        ui_go_where_asked();
    else if (end == WORK_OUT_OF_MEMORY)
        ui_splash(HZ * 2, ui_tr(PUZZLES_NO_MEMORY_FOR_THAT));
    return false;
}

void play_long(const char *what, void (*step)(void))
{
    enum work_end end;

    save_puzzle();
    ui_say_now(what);
    board_screen_busy(what);
    ui_boost_cpu(true);
    end = with_memory_until(step, board_screen_stop_asked);
    ui_boost_cpu(false);
    board_screen_busy(NULL);
    if (end == WORK_STOPPED)
        wait_for_release();
    else
        ui_forget_presses();
    if (end != WORK_DONE)
        back_to_saved_puzzle();
    if (end == WORK_STOPPED)
        ui_go_where_asked();
    if (end == WORK_OUT_OF_MEMORY)
        ui_splash(HZ * 2, ui_tr(PUZZLES_NO_MEMORY_FOR_THAT));
}

bool new_puzzle(void)
{
    char kind[KIND_LENGTH];
    bool had_puzzle = have_puzzle;
    enum work_end end = WORK_OUT_OF_MEMORY;

    get_kind(kind);
    ui_say_now(ui_tr(PUZZLES_MAKING));
    board_screen_busy(ui_tr(PUZZLES_MAKING));
    ui_boost_cpu(true);
    have_puzzle = false;
    for (int i = 0; i < TRIES && end == WORK_OUT_OF_MEMORY; i++) {
        if (i > 0)
            start_again(kind);
        end = with_memory_until(make_puzzle, board_screen_stop_asked);
    }
    ui_boost_cpu(false);
    board_screen_busy(NULL);
    if (end == WORK_STOPPED)
        wait_for_release();
    else
        ui_forget_presses();
    if (end == WORK_OUT_OF_MEMORY)
        ui_splash(HZ * 2, ui_tr(PUZZLES_NO_MEMORY_FOR_SUCH));
    if (end != WORK_DONE) {
        if (had_puzzle)
            back_to_saved_puzzle();
        else
            start_again(NULL);
        music_refused = false;
        if (end == WORK_STOPPED)
            ui_go_where_asked();
    }
    return end == WORK_DONE;
}

/* ---- the app ---- */

static void leave(enum plugin_status status)
{
    may_speak = status != PLUGIN_USB_CONNECTED && status != PLUGIN_POWEROFF;
    if (!with_memory(save_puzzle))      /* below a menu it can be short */
        close_file();
}

static void run(void)
{
    static const struct ui_app app = {
        .name = "puzzles", .first = &board_screen, .leave = leave,
        .uses_plugin_buffer = true, .leaves_before_usb = true,
        .texts = &puzzles_texts,
    };

    ui_theme_load();            /* the puzzle needs its colours */
    back_to_saved_puzzle();
    result = ui_run(&app);
}

/* The searches for a puzzle go deeper than the main stack has room for */
static void run_with_large_stack(void)
{
    puzzles_texts.load(&puzzles_texts);    /* before the puzzle takes it all */

    size_t size = puzzle_stack_size(heap_open());
    long *stack = heap_take_stack(size);

    if (!stack) {
        if (!music_refused)
            ui_splash(HZ * 2, ui_tr(PUZZLES_NO_MEMORY_FOR_SUCH));
        result = PLUGIN_OK;
        return;
    }
    heap_clear();
    thread = rb->create_thread(run, stack, size, 0, "puzzles"
                               IF_PRIO(, PRIORITY_USER_INTERFACE)
                               IF_COP(, CPU));
    rb->thread_wait(thread);
    if (ui_usb_unanswered())
        heap_give_to_usb();
}

static void put_touch_back(void)
{
    rb->touchscreen_set_mode(rb->global_settings->touch_mode);
    ui_dark_exit();             /* fatal() left ui_run() */
    /* the heap's mark: what is in it is garbage the next time */
    if (giant_buffer)
        memset(giant_buffer, 0, 4);
}

enum plugin_status plugin_start(const void *parameter)
{
    (void)parameter;
    rb_atexit(put_touch_back);
    run_with_large_stack();
    return result;
}
