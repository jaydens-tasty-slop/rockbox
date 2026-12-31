/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Keybox's screens: what locks it, what it asks before something is lost, and
 * that a change waits for the password after a minute in the dark, unseen. */
#include "player.h"
#include "../../keybox/keybox.h"
#include "../../keybox/keyboard.h"
#include "../ui/ui_files.h"
#include <sys/mman.h>

static struct { long failures, tried; } *counts;    /* all processes' */
static const char *what;
static unsigned char empty_card[CARD_IMAGE];

static void check(bool is_good, const char *wanted)
{
    counts->tried++;
    if (is_good)
        return;
    counts->failures++;
    printf("FAILED: %s: %s, at \"%s\"\n", what, wanted, ui_current()->name);
}

/* ---- the player ---- */

static long now;
static bool light = true, cable, was_cleared;
static struct plugin_api player;

static bool light_is_on(bool ignore) { (void)ignore; return light; }
static bool has_cable(void) { return cable; }
static void clear(void) { was_cleared = true; }

static bool is_card_full;
static ssize_t (*write_file)(int file, const void *data, size_t size);
static ssize_t write_if_room(int file, const void *data, size_t size)
{
    return is_card_full ? 0 : write_file(file, data, size);
}

/* ---- the UI library ---- */

struct ui_colors ui_colors;
struct ui_metrics ui_metrics = { .margin = 2, .gap = 4, .header = 20,
    .button = 20, .row = 20, .target = 20, .icon = 12, .text = 12 };
static const struct ui_app *app;
static struct { const struct ui_screen *screen; int focus; } stack[8];
static int depth, focus;
static bool (*menu_must_close)(void);
static char seen[2000];                 /* all text of the screen */
static const char *asked;               /* the last question */
static const char *last_failure;        /* what it was told */
static bool answer;
static int chosen = -1;                 /* in a menu */
static int reset_answer = -1;           /* in the list that asks first */
static bool is_reset_asked;
static const char *to_type;             /* in Rockbox's keyboard */
static void (*during_keyboard)(void);
static bool was_closed;                 /* the keyboard, by the app */
static void (*script)(void);

const struct ui_screen *ui_current(void) { return stack[depth - 1].screen; }
int ui_focus(void) { return focus; }
void ui_set_focus(int id) { focus = id; }

static void show_current(int the_focus)
{
    focus = the_focus;
    if (ui_current()->enter)
        ui_current()->enter();
}

void ui_push(const struct ui_screen *screen)
{
    if (depth)
        stack[depth - 1].focus = focus;
    stack[depth++].screen = screen;
    show_current(0);
}

void ui_replace(const struct ui_screen *screen)
{
    stack[depth - 1].screen = screen;
    show_current(0);
}

void ui_pop(void)
{
    if (depth > 1)
        depth--;
    show_current(stack[depth - 1].focus);
}

enum plugin_status ui_run(const struct ui_app *the_app)
{
    app = the_app;
    ui_push(app->first);
    script();
    app->leave(PLUGIN_OK);
    return PLUGIN_OK;
}

void ui_close_menus_when(bool (*hook)(void)) { menu_must_close = hook; }

bool ui_confirm(const char *question)
{
    asked = question;
    return answer;
}

bool ui_confirm_name(const char *format, const char *name)
{
    (void)name;
    return ui_confirm(format);
}

int ui_choose(const char *title, const char *const *options, int count,
              int selected)
{
    is_reset_asked = !strncmp(title, "Delete all", 10) && count == 2 &&
                     selected == 0 && !strncmp(options[0], "No", 2);
    return reset_answer;
}

int ui_app_menu(const struct ui_app_menu *menu)
{
    (void)menu;
    return chosen;
}

bool ui_edit_text(char *text, size_t size)
{
    if (during_keyboard)
        during_keyboard();
    was_closed = menu_must_close();
    if (to_type)
        rb->strlcpy(text, to_type, size);
    return true;
}

static void see(const char *text)
{
    rb->strlcat(seen, text ? text : "", sizeof(seen));
    rb->strlcat(seen, "|", sizeof(seen));
}

void ui_text(struct rect r, const char *text, ui_color color,
             enum ui_align align)
{
    (void)r, (void)color, (void)align;
    see(text);
}

int ui_text_wrapped(struct rect r, const char *text, ui_color color,
                    enum ui_align align)
{
    ui_text(r, text, color, align);
    return 12;
}

void ui_header(struct rect *area, const char *title, bool menu)
{
    (void)area, (void)menu;
    see(title);
}

void ui_button(struct rect r, const char *label, enum ui_button_style style,
               int id)
{
    (void)r, (void)style, (void)id;
    see(label);
}

void ui_buttons_in(struct rect r, struct ui_choice one, struct ui_choice other)
{
    (void)r;
    see(one.label);
    see(other.label);
}

void ui_list(struct rect r, struct ui_list *list)
{
    for (int i = 0; i < list->count; i++)
        list->draw_row(r, i, false);
}

void ui_list_row(struct rect r, enum ui_icon icon, const char *label,
                 const char *value)
{
    (void)r, (void)icon;
    see(label);
    see(value);
}

void ui_message(struct rect r, enum ui_icon icon, const char *title,
                const char *detail)
{
    (void)r, (void)icon;
    see(title);
    see(detail);
}

int ui_text_width(const char *text) { return 6 * strlen(text); }

int ui_text_wrapped_height(int width, const char *text)
{
    (void)width, (void)text;
    return 12;
}

const char *ui_line_that_fits(int width, const char *text, const char *shorter)
{
    (void)width, (void)shorter;
    return text;
}

struct rect ui_screen_area(void) { return (struct rect){ 0, 0, 128, 160 }; }

struct rect ui_cut_button_row(struct rect *area)
{
    return rect_cut_bottom(area, 20);
}

bool ui_list_event(struct ui_list *list, const struct ui_event *event)
{
    (void)list, (void)event;
    return false;
}

void ui_card(struct rect r, int id) { (void)r, (void)id; }

void ui_icon(struct rect r, enum ui_icon icon, ui_color color)
{
    (void)r, (void)icon, (void)color;
}

void ui_icon_button(struct rect r, enum ui_icon icon,
                    enum ui_button_style style, int id)
{
    (void)r, (void)icon, (void)style, (void)id;
}

void ui_circle(int x, int y, int radius, ui_color color)
{
    (void)x, (void)y, (void)radius, (void)color;
}

void ui_toast(const char *text) { (void)text; }
void ui_toast_long(const char *text) { last_failure = text; }
void ui_redraw(void) { }
void ui_redraw_rect(struct rect r) { (void)r; }
void ui_quit(void) { }
void ui_set_poll_rate(int per_second) { (void)per_second; }

/* ---- the user ---- */

enum { ID_SAVE = 1, ID_EDIT, ID_DELETE, ID_ROWS = 100 };    /* the screens' */
enum { ROW_USER = ID_ROWS + 1 };

static bool is_at(const char *screen)
{
    return !strcmp(ui_current()->name, screen);
}

static bool sees(const char *text)
{
    bool is_there;

    seen[0] = '\0';
    ui_current()->draw();
    is_there = strstr(seen, text);
    memset(seen, 0, sizeof(seen));
    return is_there;
}

static void press(int target)
{
    struct ui_event event = { .type = UI_ACTIVATE, .target = target };

    ui_set_focus(target);
    ui_current()->event(&event);
}

static void press_back(void)
{
    struct ui_event event = { .type = UI_KEY_BACK };

    if (!ui_current()->event(&event))
        ui_pop();
}

static void press_menu(void)
{
    struct ui_event event = { .type = UI_KEY_MENU };

    ui_current()->event(&event);
}

static void press_key(int key)
{
    int target = KEYBOARD_FIRST_ID;

    while (keyboard_key(target) != key && target < KEYBOARD_FIRST_ID + 50)
        target++;
    press(target);
}

static void enter_password(const char *password)
{
    while (*password)
        press_key(*password++);
    press_key(KEYBOARD_DONE);
}

static void wait_in_the_dark(int seconds)
{
    light = false;
    for (int i = 0; i < seconds; i++) {
        app->poll();
        now += HZ;
    }
    app->poll();
}

/* ---- the file ---- */

static unsigned char file_before[4096];
static int size_before;

static int read_keybox(unsigned char *data)
{
    int file = rb->open("/keybox.dat", O_RDONLY);
    int size = rb->read(file, data, sizeof(file_before));

    rb->close(file);
    return size;
}

static bool file_is_as_before(void)
{
    static unsigned char data[sizeof(file_before)];

    return read_keybox(data) == size_before &&
           !memcmp(data, file_before, size_before);
}

/* ---- the tests ---- */

extern char __data_start[], _end[];

/* Is it in any of the program's variables? (as in vault_test.c) */
__attribute__((no_sanitize("address", "undefined")))
static bool is_in_memory(const char *secret)
{
    for (const char *at = __data_start; at + 20 < _end; at++) {
        int same = 0;
        while (same < 20 && at[same] == secret[same])
            same++;
        if (same == 20)
            return true;
    }
    return false;
}

/* Not a constant of the program's */
static void make_secret(char secret[FIELD_SIZE])
{
    for (int i = 0; i < 20; i++)
        secret[i] = 'a' + (i * 7 + 3) % 26;
    secret[20] = '\0';
}

/* Up to the entry's screen */
static void open_entry(void)
{
    check(is_at("unlock"), "it starts locked");
    enter_password("ab");
    check(is_at("unlock"), "a wrong password opens nothing");
    enter_password("rr");
    check(is_at("list") && sees("Zebra"), "the right one does");
    press(ID_ROWS);
    check(is_at("entry"), "the entry opens");
}

static void change_user(const char *secret)
{
    open_entry();
    press(ID_EDIT);
    to_type = secret;
    press(ROW_USER);
    to_type = NULL;
    check(is_at("edit") && sees(secret), "the change shows");
    check(is_in_memory(secret), "and is in the memory");
}

static void ask_again(const char *secret)
{
    change_user(secret);
    wait_in_the_dark(59);
    check(is_at("edit"), "not within a minute");
    was_cleared = false;
    wait_in_the_dark(3);
    check(is_at("password") && was_cleared, "it asks for the password");
    check(!sees(secret) && !sees("Zebra") && !sees("sesame"),
          "nothing of the entry shows");
    check(edit_has_changes(), "the change is kept");
}

static void check_forgotten(const char *secret, const char *when)
{
    check(!is_in_memory(secret) && !vault.is_open && !edit_has_changes(),
          when);
    check(file_is_as_before(), "and nothing is written");
}

static void change_is_kept(void)
{
    char secret[FIELD_SIZE];

    make_secret(secret);
    ask_again(secret);
    wait_in_the_dark(200);
    check(is_at("password"), "and goes on asking");
    light = true;
    enter_password("ab");
    check(is_at("password") && !sees(secret), "a wrong password");
    check(edit_has_changes() && file_is_as_before(), "changes nothing");
    app->poll();
    enter_password("rr");
    check(is_at("edit") && ui_focus() == ROW_USER, "back in the same field");
    check(sees(secret), "with the text as typed");
    check(file_is_as_before(), "still not saved");
    wait_in_the_dark(62);
    check(is_at("password"), "it asks a second time");
    enter_password("rr");
    press(ID_SAVE);
    check(is_at("entry") && !strcmp(vault.of[0].user, secret), "saved");
    check(!file_is_as_before(), "in the file");
}

static void change_is_discarded(void)
{
    char secret[FIELD_SIZE];

    make_secret(secret);
    ask_again(secret);
    light = true;
    answer = false;
    press_back();
    check(is_at("password") && edit_has_changes(), "Back, no: it stays");
    check(strstr(asked, "will be lost"), "the question says so");
    answer = true;
    press_back();
    check(is_at("unlock"), "Back, yes: locked");
    check_forgotten(secret, "all is forgotten");
}

static void cable_while_asked(void)
{
    char secret[FIELD_SIZE];

    make_secret(secret);
    ask_again(secret);
    light = true;
    cable = true;
    menu_must_close();                  /* the menu is open */
    check_forgotten(secret, "a cable in the menu: forgotten");
    app->poll();
    check(is_at("unlock"), "and locked");
}

static void plug_in(void) { cable = true; }

static void cable_in_the_keyboard(void)
{
    char secret[FIELD_SIZE];

    make_secret(secret);
    ask_again(secret);
    light = true;
    answer = true;
    chosen = 0;                         /* Other characters */
    during_keyboard = plug_in;
    press_menu();
    check(was_closed, "a cable closes the keyboard");
    app->poll();
    check(is_at("unlock"), "locked");
    check_forgotten(secret, "all is forgotten");
}

static void minute_passes(void)
{
    light = false;
    menu_must_close();
    now += 61 * HZ;
}

static void dark_in_the_keyboard(void)
{
    char secret[FIELD_SIZE];

    make_secret(secret);
    ask_again(secret);
    light = true;
    app->poll();
    answer = true;
    chosen = 0;
    during_keyboard = minute_passes;
    to_type = "typed";
    press_menu();
    check(was_closed, "the keyboard closes in the dark");
    app->poll();
    check(is_at("password") && edit_has_changes(), "it asks again");
    light = true;
    enter_password("rr");
    check(is_at("edit") && sees(secret), "without what was typed before");
}

/* The app is left after this one, and run_app() looks */
static void left_while_asked(void)
{
    char secret[FIELD_SIZE];

    make_secret(secret);
    ask_again(secret);
}

static void switched_off_while_asked(void)
{
    char secret[FIELD_SIZE];

    make_secret(secret);
    ask_again(secret);
    app->leave(PLUGIN_POWEROFF);
    check_forgotten(secret, "forgotten");
    app->poll();
    check(is_at("unlock"), "locked if switching off fails");
}

static void nothing_changed(void)
{
    open_entry();
    press(ID_EDIT);
    wait_in_the_dark(62);
    check(is_at("unlock") && !vault.is_open, "locked");
}

static void delete_asks(void)
{
    open_entry();
    answer = false;
    press(ID_DELETE);
    check(asked && !strncmp(asked, "Delete", 6), "it asks");
    check(is_at("entry") && vault.count == 1 && file_is_as_before(),
          "no: nothing is deleted");
    answer = true;
    press(ID_DELETE);
    check(is_at("list") && vault.count == 0 && !file_is_as_before(),
          "yes: it is");
}

static void reset_asks(void)
{
    check(is_at("unlock"), "it starts locked");
    chosen = 0;                         /* Reset Keybox */
    for (reset_answer = -1; reset_answer <= 0; reset_answer++) {
        is_reset_asked = false;
        press_menu();
        check(is_reset_asked, "it asks, and No is chosen");
        check(is_at("unlock") && file_is_as_before(), "no: all is kept");
    }
    reset_answer = 1;
    press_menu();
    app->poll();
    check(is_at("start") && !file_is_as_before(), "yes: all is deleted");
}

static void failed_save_is_told(void)
{
    char secret[FIELD_SIZE];

    make_secret(secret);
    change_user(secret);
    is_card_full = true;
    press(ID_SAVE);
    check(last_failure && !strncmp(last_failure, "Not saved", 9),
          "it says so");
    check(is_at("edit") && sees(secret), "the change is still there");
    check(file_is_as_before(), "and so is the file");
}

static int run_app(void)
{
    static const struct vault_entry entry = { "Zebra", "me", "sesame" };
    char secret[FIELD_SIZE];

    vault_look();
    vault_create("rr");
    vault_add(&entry);
    vault_lock();
    size_before = read_keybox(file_before);
    player = *rb;
    player.current_tick = &now;
    player.is_backlight_on = light_is_on;
    player.usb_inserted = has_cable;
    player.lcd_clear_display = clear;
    write_file = player.write;
    player.write = write_if_room;
    rb = &player;
    plugin_start(NULL);
    make_secret(secret);
    check(!is_in_memory(secret) && !vault.is_open && !vault.of[0].title[0],
          "all is forgotten on leaving");
    fflush(stdout);
    return 0;
}

static void run(void (*the_script)(void), const char *name)
{
    what = name;
    script = the_script;
    card_put_back(empty_card);
    counts->failures += in_child(run_app, -1, NULL) != 0;
}

int main(void)
{
    counts = mmap(NULL, sizeof(*counts), PROT_READ | PROT_WRITE,
                  MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    card_make();
    card_copy(empty_card);
    run(change_is_kept, "a change is kept");
    run(change_is_discarded, "a change is discarded");
    run(cable_while_asked, "a cable while asked");
    run(cable_in_the_keyboard, "a cable in the keyboard");
    run(dark_in_the_keyboard, "dark in the keyboard");
    run(left_while_asked, "left while asked");
    run(switched_off_while_asked, "switched off while asked");
    run(nothing_changed, "nothing changed");
    run(open_entry, "left");
    run(delete_asks, "Delete");
    run(reset_asks, "Reset");
    run(failed_save_is_told, "a full card");
    printf("Keybox's screens: %ld checks, %ld failed\n", counts->tried,
           counts->failures);
    return counts->failures != 0;
}
