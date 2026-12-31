/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The core's screens for one of the stock plugins, which a test includes after
 * this: what the user does is a list of struct input. */
#ifndef SCREENS_H
#define SCREENS_H

#include "player.h"
#undef logf
#undef creat

#define HAVE_PLUGIN_REPAIRS
#define NOICON 0
#define CONFIG_KEYPAD 1
#define SAMSUNG_YH92X_PAD 2
#define SAMSUNG_YH820_PAD 3
#define SCREEN_MAIN 0
#define TIMEOUT_NOBLOCK 0
#define ID2P(id) ""
#define TIMEOUT_BLOCK (-1)
#define NB_SCREENS 1
#define PLUGIN_OK 0
#define PLUGIN_ERROR 1
#define YESNO_YES 0
#define YESNO_NO 1
#define PLUGIN_USB_CONNECTED 2

enum plugin_status { STATUS };
enum { ACTION_STD_OK = 1, ACTION_STD_CONTEXT, ACTION_STD_CANCEL,
       ACTION_STD_MENU,
       ACTION_REQUEST_MENUITEM, ACTION_EXIT_MENUITEM };
enum { CONTEXT_STD, CONTEXT_LIST };
struct viewport { int unused; };
struct menu_callback_with_desc { void *callback; unsigned char *desc; int icon; };
struct menu_item_ex {
    int flags;
    union { const char **strings; };
    union { const struct menu_callback_with_desc *callback_and_desc; };
};
struct gui_synclist { int position; };
struct text_message { const char **message_lines; int nb_lines; };

#define MT_RETURN_ID 0
#define MENU_HAS_DESC 0
#define MENU_ITEM_COUNT(count) (count)
#define Icon_NOICON 0
#define MENUITEM_STRINGLIST(name, title, callback, ...) \
    static const struct menu_item_ex name = { 0 }; \
    static const void *const name##_unused __attribute__((unused)) = callback

/* What the user does: a menu's item, a key, or what is typed. With a key the
 * text is the list's entry that it is pressed on, else the one before; with an
 * item, if there is any, what the menu has to call it. */
struct input { enum { MENU, KEY, TYPE } kind; int number; const char *text; };
static const struct input *next_input;
static int list_place;
static int answers;                     /* so many times "try again" */
static bool was_asked;                  /* whether to try again */
static void (*before_leaving)(void);

static int take(int kind)
{
    if ((int)next_input->kind != kind) {
        printf("FAILED: another input is wanted: %d\n", kind);
        fflush(stdout);
        _exit(60);
    }
    return next_input++->number;
}

static int do_menu(const struct menu_item_ex *menu, int *selected,
                   void *parent, bool hide)
{
    const char *name = next_input->text;
    int item = take(MENU);

    (void)selected, (void)parent, (void)hide;
    if (name && (item >= menu->flags || strcmp(menu->strings[item], name))) {
        printf("FAILED: item %d of the menu isn't %s\n", item, name);
        fflush(stdout);
        _exit(60);
    }
    return item;
}

static int get_action(int context, int timeout)
{
    int key;

    (void)context, (void)timeout;
    if (next_input->text)
        list_place = atoi(next_input->text);
    key = take(KEY);
    if (key == ACTION_STD_CANCEL && before_leaving)
        before_leaving();
    return key;
}

static int kbd_input(char *text, int size, void *unused)
{
    const char *typed = next_input->text;

    (void)unused;
    take(TYPE);
    strlcpy(text, typed, size);
    return 0;
}

static void (*after_yes)(void);         /* a test's step after the answer */

static int run_yes_no(const struct text_message *message, const void *yes,
                      const void *no)
{
    (void)message, (void)yes, (void)no;
    was_asked = true;
    if (answers == 0)
        return YESNO_NO;
    answers--;
    if (next_input[-1].kind == KEY)
        next_input--;                   /* the user leaves again */
    failing_calls = (struct calls){ 0, 0 };     /* the card is well again */
    if (after_yes)
        after_yes();
    return YESNO_YES;
}

static char last_splash[60];

static void splash(int ticks, const char *text)
{
    (void)ticks;
    strlcpy(last_splash, text, sizeof(last_splash));
}

static void splashf(int ticks, const char *format, ...)
{
    (void)ticks, (void)format;
}

static void list_init(struct gui_synclist *list, ...) { list->position = 0; list_place = 0; }
static void list_set(struct gui_synclist *list, ...) { (void)list; }
static int list_position(struct gui_synclist *list) { (void)list; return list_place; }
static bool list_key(struct gui_synclist *list, int *key)
{
    (void)list, (void)key;
    return false;
}
#undef yield
static void yield(void) {}
static void nothing(void) {}
static void scroll_stop(struct gui_synclist *list) { (void)list; }
static void progress(int now, int all, const char *format, ...)
{
    (void)now, (void)all, (void)format;
}
static void set_delay(long ticks) { (void)ticks; }
static bool user_aborts(int timeout) { (void)timeout; return false; }
static const char *get_text(int id) { (void)id; return ""; }
static bool is_folder(const char *path) { return rb->dir_exists(path); }

static char plugin_memory[60000];

static void *get_memory(size_t *size)
{
    *size = sizeof(plugin_memory);
    return plugin_memory;
}
bool playback_control(struct viewport parent[NB_SCREENS]) { (void)parent; return false; }

static struct screens_api {
    int (*open)(const char *path, int flags, ...);
    int (*close)(int file);
    ssize_t (*read)(int file, void *data, size_t size);
    ssize_t (*write)(int file, const void *data, size_t size);
    int (*remove)(const char *path);
    bool (*file_exists)(const char *path);
    bool (*dir_exists)(const char *path);
    int (*creat)(const char *path, int mode);
    int (*read_line)(int file, char *line, int size);
    off_t (*ffilesize)(int file);
    off_t (*lseek)(int file, off_t offset, int whence);
    int (*ftruncate)(int file, off_t size);
    __typeof__(snprintf) *snprintf;
    __typeof__(strlen) *strlen;
    __typeof__(strlcpy) *strlcpy;
    __typeof__(strchr) *strchr;
    __typeof__(strcmp) *strcmp;
    __typeof__(strncmp) *strncmp;
    __typeof__(memcmp) *memcmp;
    __typeof__(memcpy) *memcpy;
    __typeof__(memset) *memset;
    __typeof__(rand) *rand;
    __typeof__(do_menu) *do_menu;
    __typeof__(get_action) *get_action;
    __typeof__(kbd_input) *kbd_input;
    __typeof__(run_yes_no) *gui_syncyesno_run;
    __typeof__(splash) *splash;
    __typeof__(splashf) *splashf;
    __typeof__(list_init) *gui_synclist_init;
    __typeof__(list_set) *gui_synclist_draw, *gui_synclist_set_nb_items,
        *gui_synclist_set_title, *gui_synclist_select_item;
    __typeof__(list_position) *gui_synclist_get_sel_pos;
    __typeof__(list_key) *gui_synclist_do_button;
    __typeof__(yield) *yield;
    __typeof__(nothing) *lcd_clear_display, *lcd_update, *reload_directory,
        *button_clear_queue;
    __typeof__(scroll_stop) *gui_synclist_scroll_stop;
    __typeof__(progress) *splash_progress;
    __typeof__(set_delay) *splash_progress_set_delay;
    __typeof__(user_aborts) *action_userabort;
    __typeof__(get_text) *str;
    __typeof__(get_memory) *plugin_get_buffer, *plugin_get_audio_buffer;
    __typeof__(memmove) *memmove;
    __typeof__(strcpy) *strcpy;
    __typeof__(strcat) *strcat;
    __typeof__(strrchr) *strrchr;
    __typeof__(strcasestr) *strcasestr;
    __typeof__(atoi) *atoi;
    long *current_tick;
} screens = {
    .snprintf = snprintf, .strlen = strlen, .strlcpy = strlcpy,
    .strchr = strchr, .strcmp = strcmp, .strncmp = strncmp, .memcmp = memcmp, .memcpy = memcpy,
    .memset = memset, .rand = rand, .do_menu = do_menu,
    .get_action = get_action, .kbd_input = kbd_input,
    .gui_syncyesno_run = run_yes_no, .splash = splash, .splashf = splashf,
    .gui_synclist_init = list_init, .gui_synclist_draw = list_set,
    .gui_synclist_set_nb_items = list_set, .gui_synclist_set_title = list_set,
    .gui_synclist_select_item = list_set,
    .gui_synclist_get_sel_pos = list_position,
    .gui_synclist_do_button = list_key, .yield = yield,
    .lcd_clear_display = nothing, .lcd_update = nothing,
    .reload_directory = nothing, .button_clear_queue = nothing,
    .gui_synclist_scroll_stop = scroll_stop,
    .splash_progress = progress, .splash_progress_set_delay = set_delay,
    .action_userabort = user_aborts, .str = get_text,
    .plugin_get_buffer = get_memory, .plugin_get_audio_buffer = get_memory,
    .memmove = memmove, .strcpy = strcpy, .strcat = strcat,
    .strrchr = strrchr, .strcasestr = strcasestr, .atoi = atoi,
    .dir_exists = is_folder,
};

static int create(const char *path, int mode)
{
    (void)mode;
    return rb->open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
}

/* Before the plugin starts */
static void set_inputs(const struct input *inputs)
{
    screens.open = rb->open;
    screens.creat = create;
    screens.close = rb->close;
    screens.read = rb->read;
    screens.write = rb->write;
    screens.remove = rb->remove;
    screens.file_exists = rb->file_exists;
    screens.read_line = rb->read_line;
    screens.ffilesize = rb->ffilesize;
    screens.lseek = rb->lseek;
    screens.ftruncate = rb->ftruncate;
    screens.current_tick = rb->current_tick;
    next_input = inputs;
}

#define rb (&screens)
#endif
