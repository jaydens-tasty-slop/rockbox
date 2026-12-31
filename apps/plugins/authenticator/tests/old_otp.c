/* SPDX-License-Identifier: GPL-2.0-or-later */
/* otp.c in a test: old_source.c is otp.c without its includes of lib/. Its
 * screens answer nothing; only its sums and its files are used. */
#include "support.h"

int hmac_sha1(const void *key, size_t keylen, const void *in, size_t inlen,
              void *resbuf);

#define CONFIG_RTC 1
#define PLUGIN_OK 0
#define PLUGIN_ERROR 1
#define TEXT_CENTER 1
#define TEXT_UNDERLINE 2
#define C_RED 4
#define LAST_STYLE_ITEM { 0, 0 }
#define SHOW_ALL 0
#define BROWSE_SELECTONLY 1
#define BROWSE_NO_CONTEXT_MENU 2
#define BROWSE_SELECTED 4
#define Icon_NOICON 0
#define YESNO_NO 1
#define pla_main_ctx NULL
#define MENUITEM_STRINGLIST(name, title, callback, ...) \
    static const char *name##_[] = { __VA_ARGS__ }; \
    static const struct menu_item_ex name

enum plugin_status { STATUS };
enum yesno_res { ANSWER };
enum { PLA_LEFT, PLA_RIGHT, PLA_SELECT, PLA_CANCEL, PLA_EXIT, BUTTON_REL = 8 };
struct menu_item_ex { int unused; };
struct button_mapping { int unused; };
struct text_message { const char **lines; int count; };
struct style_text { int index, flags; };
struct browse_context {
    int dirfilter, flags, icon;
    const char *root;
    char *buf;
    int bufsize;
};

static const char *import_path;

static int answer_nothing() { return -1; }
static int browse_to_import(struct browse_context *browse)
{
    snprintf(browse->buf, browse->bufsize, "%s", import_path);
    browse->flags |= BROWSE_SELECTED;
    return 0;
}

#define pluginlib_getaction(...) PLA_EXIT
#define exit_on_usb(button)
#define display_text(...)
#define FONT_UI 0
#define GO_TO_PREVIOUS -2
#define GO_TO_ROOT -1

static const struct test_api *real(void) { return rb; }
/* What it calls: the test's functions, and some more */
struct merged_api {
    struct test_api;
    int (*rockbox_browse)(struct browse_context *browse);
    int (*splash)(), (*splashf)(), (*kbd_input)(), (*do_menu)(),
        (*button_get)(), (*yield)(), (*lcd_putsf)(), (*lcd_update)(),
        (*lcd_clear_display)(), (*lcd_setfont)(), (*gui_syncyesno_run)();
    int (*fdprintf)(int file, const char *format, ...);
    char *(*strtok_r)(char *text, const char *separators, char **save);
    void *(*memmove)(void *to, const void *from, size_t size);
    void *(*plugin_get_buffer)(size_t *size);
};
static struct merged_api merged;
#define rb (&merged)
#include "old_source.c"
#undef rb

static int write_text(int file, const char *format, ...)
{
    return write(file, format, strlen(format));
}

static void set_up(void)
{
    static struct account_t memory[50];

    memcpy(&merged, real(), sizeof(struct test_api));
    merged.splash = merged.splashf = answer_nothing;
    merged.rockbox_browse = browse_to_import;
    merged.strtok_r = strtok_r;
    merged.memmove = memmove;
    merged.fdprintf = write_text;
    accounts = memory;
    max_accts = ARRAYLEN(memory);
}

bool old_load(void)
{
    set_up();
    next_slot = time_offs = 0;
    return read_accts();
}

void old_save(void) { save_accts(); }
int old_count(void) { return next_slot; }
const void *old_account(int index) { return &accounts[index]; }
int old_zone(void) { return time_offs; }
void old_set_zone(int zone) { set_up(); time_offs = zone; }

int old_zone_of(const char *label)
{
    set_up();
    return get_time_seconds(label);
}

void old_import(const char *path)
{
    set_up();
    import_path = path;
    add_acct_file();
}

int old_code(const uint8_t *secret, size_t length, uint64_t counter,
             int digits)
{
    return HOTP((unsigned char *)secret, length, counter, digits);
}
