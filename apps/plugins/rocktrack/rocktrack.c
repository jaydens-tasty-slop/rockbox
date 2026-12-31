/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * RockTrack: a pocket tracker. Entry point, start menu, files, setup and
 * the editor loop. Design: DESIGN.md.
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
#include "rt.h"
#include "lib/at_poweroff.h"
#include "lib/configfile.h"
#include "lib/display_text.h"
#include "lib/helper.h"
#include "lib/ui/ui_saved.h"
#include "lib/ui/ui_internal.h"
#include "lib/ui/ui_linebreak.h"
#include "plugintexts/rocktrack_english.h"
#ifdef HAVE_TOUCHSCREEN
#include "touch.h"
#define app_splash ui_splash        /* a tap ends it */
#else
#define app_splash rb->splash       /* the keys' version has no ui_run() */
#endif
#if CONFIG_KEYPAD == YP3_PAD
#include "lib/text_screen.h"
#ifdef HAVE_KEY_TEXT
/* RT_LEAVE is the Home chord: the keymap gives its words */
#define RT_EXIT_HINT "To leave: press %s, then choose Quit."
#elif defined(TS17_LARK)
/* RT_LEAVE is a tap of on/off on the TS17 */
#define RT_EXIT_HINT \
    "To leave: tap the on/off button, then choose Quit."
#else
/* RT_LEAVE is the Home chord, which the YP3-S's keys give as Up+Right */
#define RT_EXIT_HINT \
    "To leave: press Up + Left (YP3-S: Up + Right), then choose Quit."
#endif
#endif

struct app app;
struct settings cfg = {
    .textsize = 0, .follow = true, .smooth = true,
    .beat = 4, .bar = 16, .decimal = false, .newrows = 64,
#ifdef HAVE_TOUCHSCREEN
    .channels = 4, .editstep = 1,
#endif
};

static int cfg_smooth = 1, cfg_follow = 1, cfg_decimal;
static const char *const size_names[] = { "auto", "small", "large" };
static const char *const noyes[] = { "no", "yes" };
static struct configdata config[] = {
    { TYPE_ENUM, 0, 3, { .int_p = &cfg.textsize }, "text size",
      (char **)size_names },
    { TYPE_ENUM, 0, 2, { .int_p = &cfg_follow }, "follow", (char **)noyes },
    { TYPE_INT, 0, 16, { .int_p = &cfg.editstep }, "edit step", NULL },
    { TYPE_ENUM, 0, 2, { .int_p = &cfg_smooth }, "smooth", (char **)noyes },
    { TYPE_INT, 2, 16, { .int_p = &cfg.beat }, "beat", NULL },
    { TYPE_INT, 4, 64, { .int_p = &cfg.bar }, "bar", NULL },
    { TYPE_ENUM, 0, 2, { .int_p = &cfg_decimal }, "decimal", (char **)noyes },
    { TYPE_INT, 16, 256, { .int_p = &cfg.newrows }, "new rows", NULL },
#ifdef HAVE_TOUCHSCREEN
    { TYPE_INT, 2, 8, { .int_p = &cfg.channels }, "channels shown", NULL },
#endif
};

static long preview_until;
static bool preview_on;
bool app_in_editor;

/* ---- small helpers used by the views ---- */

void app_message(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    rb->vsnprintf(app.msg, sizeof(app.msg), fmt, ap);
    va_end(ap);
#ifdef HAVE_TOUCHSCREEN
    ui_toast(app.msg);
#else
    app.msg_until = *rb->current_tick + 2 * HZ;
    app.dirty = true;
#endif
}

void app_changed(void)
{
    app.modified = true;
    app.dirty = true;
}

void app_set_view(int view)
{
    app.view = view;
    app.hint = false;
    app.dirty = true;
}

void app_preview(int ins, int note)
{
    eng_note(0, ins, note);
    preview_on = true;
    preview_until = *rb->current_tick + HZ * 4 / 10;
    app.last_note = note;
#ifdef HAVE_TOUCHSCREEN
    touch_wake();
#endif
}

/* The end of a preview, unless what plays it is still held; true while one
 * sounds */
bool app_preview_poll(bool is_held)
{
    if (preview_on && !is_held && TIME_AFTER(*rb->current_tick, preview_until)) {
        eng_release(0);
        preview_on = false;
    }
    return preview_on;
}

void app_play(int mode)
{
    if (mode == PLAY_PATTERN)
        eng_play(PLAY_PATTERN, app.ord, 0);
    else
        eng_play(PLAY_SONG, app.ord, app.view == VIEW_PATTERN ? app.row : 0);
}

void app_play_toggle(void)
{
    if (eng_mode() != PLAY_STOP)
        eng_stop();
    else if (app.view == VIEW_SONG)
        app_play(PLAY_SONG);
    else
        app_play(PLAY_PATTERN);
    app.dirty = true;
}

/* true: a channel's meter was above zero */
bool app_meters_fall(void)
{
    bool moved = false;
    for (int i = 0; i < song.nch; i++)
        if (eng_peak[i]) {
            eng_peak[i] = eng_peak[i] * 3 / 4;
            moved = true;
        }
    return moved;
}

/* -1: every channel sounds */
void app_solo(int channel)
{
    for (int i = 0; i < MAX_CH; i++)
        eng_mute[i] = channel >= 0 && i != channel;
}

void app_message_two(const char *text, int first, int second)
{
    char message[sizeof(app.msg)];

    fmt_two(message, sizeof(message), text, first, second);
    app_message("%s", message);
}

/* After an undo/redo, show what changed. */
void app_after_undo(void)
{
    if (undo_where.kind == U_CELL) {
        for (int o = 0; o < song.nord; o++)
            if (song.ord[o] == undo_where.a) {
                if (song.ord[app.ord] != undo_where.a)
                    app.ord = o;
                app.row = undo_where.b;
                app.ch = undo_where.c;
                break;
            }
    } else if (undo_where.kind == U_IPARAM) {
        app.cur_ins = undo_where.a;
    }
    pattern_clamp();
    app_changed();
}

bool app_confirm(const char *line1, const char *line2)
{
    const char *lines[] = { line1, line2 };
    const struct text_message msg = { lines, line2 ? 2 : 1 };
    bool yes = rb->gui_syncyesno_run(&msg, NULL, NULL) == YESNO_YES;
    app.dirty = true;
    return yes;
}

int app_menu(const char *title, const ui_text_id *entries, int count,
             int *selected)
{
    enum { MOST_ENTRIES = 11 };
    const char *texts[MOST_ENTRIES], *ordered[MOST_ENTRIES];
    const struct menu_callback_with_desc description = {
        NULL, (unsigned char *)title, Icon_NOICON
    };
    const struct menu_item_ex menu = {
        MT_RETURN_ID | MENU_HAS_DESC | MENU_ITEM_COUNT(count),
        { .strings = ordered }, { .callback_and_desc = &description }
    };

    ui_tr_all(texts, entries, count);
    ui_order_entries(ordered, texts, count);
    return rb->do_menu(&menu, selected, NULL, false);
}

static const char *pick_exts;

static bool show_item(char *name, int attr, struct tree_context *tc)
{
    (void)tc;
    if (attr & ATTR_DIRECTORY)
        return true;
    const char *dot = rb->strrchr(name, '.');
    if (!dot)
        return false;
    /* pick_exts: ".xm.mod.mid" */
    const char *p = pick_exts;
    int n = rb->strlen(dot);
    while ((p = rb->strcasestr(p, dot))) {
        if (p[n] == 0 || p[n] == '.')
            return true;
        p++;
    }
    return false;
}

bool app_pick_file(char *path, size_t len, const char *title,
                   const char *exts)
{
    const char *root = path[0] ? path : RT_SONG_DIR;
    char start[MAX_PATH];
    /* a trailing slash opens the folder rather than its parent */
    rb->snprintf(start, sizeof(start), "%s/", rb->dir_exists(root) ? root
                                                                   : "");
    pick_exts = exts;
    struct browse_context browse = {
        .dirfilter = SHOW_ALL,
        .flags = BROWSE_SELECTONLY | BROWSE_NO_CONTEXT_MENU |
                 BROWSE_DIRFILTER,
        .title = (char *)title,
        .icon = Icon_NOICON,
        .root = start,
        .buf = path,
        .bufsize = len,
        .callback_show_item = show_item,
    };
    path[0] = 0;
    rb->rockbox_browse(&browse);
    app.dirty = true;
    rb->lcd_setfont(RT_FONT);
    return (browse.flags & BROWSE_SELECTED) && path[0];
}

/* ---- files ---- */

static void reset_cursor(void)
{
    app.ord = app.row = app.ch = 0;
    app.field = 0;
    app.sline = 0;
    app.ifield = 0;
    app.cur_ins = 1;
    app.marking = false;
    app.pen_note = 49;
    app.pen_evvol = 0;
    app.pen_vol = 0x50;
    app.pen_fx = 0;
    app.pen_param = 0x47;
    app_solo(-1);
    undo_clear();
}

static bool ext_is(const char *path, const char *ext)
{
    const char *dot = rb->strrchr(path, '.');
    return dot && !rb->strcasecmp(dot, ext);
}

/* The demo songs ship read-only: nothing is ever written in their folder. */
static bool in_demo_dir(const char *path)
{
    return !rb->strncasecmp(path, RT_DEMO_DIR "/", sizeof(RT_DEMO_DIR));
}

static bool load_any(const char *path)
{
    char err[128] = "";
    int r;
    eng_stop();
    rb->splash(0, ui_tr_id(LANG_WAIT));
    if (ext_is(path, ".mod"))
        r = mod_load(path, err, sizeof(err));
    else if (ext_is(path, ".mid") || ext_is(path, ".midi"))
        r = midi_load(path, err, sizeof(err));
    else
        r = xm_load(path, err, sizeof(err));
    reset_cursor();
    app.dirty = true;
    if (r < 0) {
        app_splash(2 * HZ, err[0] ? err : ui_tr(ROCKTRACK_CANT_LOAD));
        song_new(0);
        app.path[0] = 0;
        app.modified = false;
        return false;
    }
    if (song.nch < 1 || song.nord < 1)
        song_new(0);
    /* A demo or an import has no file to save over: the first save asks
     * for a name in the song folder. */
    bool own = ext_is(path, ".xm") && !in_demo_dir(path);
    rb->strlcpy(app.path, own ? path : "", sizeof(app.path));
    app.modified = !ext_is(path, ".xm");
    return true;
}

bool app_open(void)
{
    char path[MAX_PATH] = "";
    if (app.modified && app_in_editor &&
        !app_confirm(ui_tr(ROCKTRACK_ASK_OPEN),
                     ui_tr(ROCKTRACK_CHANGES_LOST)))
        return false;
    return app_pick_file(path, sizeof(path), ui_tr(ROCKTRACK_CHOOSE_SONG),
                         ".xm.mod.mid.midi") && load_any(path);
}

static bool ask_name(char *path, size_t len, const char *ext)
{
    char name[64];
    const char *slash = rb->strrchr(path, '/');
    if (path[0] && slash) {
        rb->strlcpy(name, slash + 1, sizeof(name));
        char *dot = rb->strrchr(name, '.');
        if (dot)
            *dot = 0;
    } else {
        rb->strlcpy(name, song.name[0] ? song.name : "song", sizeof(name));
    }
    if (rb->kbd_input(name, sizeof(name), NULL) < 0 || !name[0]) {
        app.dirty = true;
        return false;
    }
    app.dirty = true;
    for (char *p = name; *p; p++)               /* a name, not a path */
        if (rb->strchr("\\/:*?\"<>|", *p))
            *p = '_';
    if (!rb->dir_exists(RT_SONG_DIR))
        rb->mkdir(RT_SONG_DIR);
    rb->snprintf(path, len, RT_SONG_DIR "/%s%s", name, ext);
    return !rb->file_exists(path) ||
           app_confirm(ui_tr(ROCKTRACK_ASK_REPLACE_FILE),
                       rb->strrchr(path, '/') + 1);
}

bool app_save(bool ask)
{
    char path[MAX_PATH];
    rb->strlcpy(path, app.path, sizeof(path));
    if ((ask || !path[0] || in_demo_dir(path)) &&
        !ask_name(path, sizeof(path), ".xm"))
        return false;
    rb->splash(0, ui_tr(ROCKTRACK_SAVING));
    if (!rb->dir_exists(RT_SONG_DIR))
        rb->mkdir(RT_SONG_DIR);
    if (xm_save(path) < 0) {
        app_splash(2 * HZ, ui_tr(ROCKTRACK_SAVE_FAILED));
        app.dirty = true;
        return false;
    }
    rb->strlcpy(app.path, path, sizeof(app.path));
    app.modified = false;
    app_message(ui_tr(ROCKTRACK_SAVED), rb->strrchr(path, '/') + 1);
    return true;
}

#ifdef HAVE_TOUCHSCREEN
void app_work_begins(void)
{
    ui_forget_presses();
}

bool app_work_is_stopped(void)
{
    return ui_interrupted();
}

void app_work_ends(void)
{
    ui_forget_presses();
}
#else
static long waiting_event;

static void system_event(long event)
{
    if (rb->default_event_handler(event) == SYS_USB_CONNECTED) {
        app.usb = true;
        app.quit = true;
    }
}

void app_work_begins(void)
{
    rb->button_clear_queue();
}

bool app_work_is_stopped(void)
{
    long button = rb->button_get(false);

    if (button == SYS_USB_CONNECTED || button == SYS_POWEROFF ||
        button == SYS_REBOOT)
        waiting_event = button;
    return waiting_event || (button != BUTTON_NONE &&
           !(button & (BUTTON_REL | BUTTON_REPEAT | SYS_EVENT)));
}

void app_work_ends(void)
{
    if (waiting_event)
        system_event(waiting_event);
    waiting_event = 0;
}
#endif

static void export_progress(int pct)
{
    rb->splash_progress(pct, 100, "%s", ui_tr(ROCKTRACK_EXPORTING));
}

void app_export_wav(void)
{
    char path[MAX_PATH];
    rb->strlcpy(path, app.path, sizeof(path));
    if (!ask_name(path, sizeof(path), ".wav"))
        return;
    eng_stop();
    int r = wav_export(path, export_progress);
    app_work_ends();
    app_splash(2 * HZ, ui_tr(r == 0 ? ROCKTRACK_WAV_SAVED
                             : r > 0 ? ROCKTRACK_EXPORT_STOPPED
                                     : ROCKTRACK_EXPORT_FAILED));
    app.dirty = true;
}

void app_export_midi(void)
{
    char path[MAX_PATH];
    rb->strlcpy(path, app.path, sizeof(path));
    if (!ask_name(path, sizeof(path), ".mid"))
        return;
    app_splash(HZ, ui_tr(midi_save(path) < 0 ? ROCKTRACK_EXPORT_FAILED
                                              : ROCKTRACK_MIDI_SAVED));
    app.dirty = true;
}

/* ---- autosave and resume ---- */

static bool kept_is_unread;     /* the song for Resume may be whole: it isn't
                                 * written over */

void app_state_save(void)
{
    char state[MAX_PATH + 96];
    int length;

    if (kept_is_unread)
        return;
    if (!rb->dir_exists(RT_DATA_DIR))
        rb->mkdir(RT_DATA_DIR);
    if (xm_save(RT_AUTOSAVE) < 0)
        return;
    length = rb->snprintf(state, sizeof(state),
                          "%d %d %d %d %d %d %d %d\n%s\n", app.modified,
                          app.view, app.ord, app.row, app.ch, app.field,
                          app.cur_ins, app.sline, app.path);
    ui_file_save(RT_STATE_FILE, state, length);
}

#ifdef HAVE_TOUCHSCREEN
/* What Resume opens has changes that no file has */
bool app_kept_is_unsaved(void)
{
    char line[MAX_PATH + 8];
    int fd = rb->open(RT_STATE_FILE, O_RDONLY);
    if (fd < 0)
        return !ui_file_is_missing(RT_STATE_FILE);
    bool unsaved = rb->read_line(fd, line, sizeof(line)) > 0 &&
                   rb->atoi(line);
    rb->close(fd);
    return unsaved && !ui_file_is_missing(RT_AUTOSAVE);
}
#endif

bool app_resume(void)
{
    bool is_loaded = load_any(RT_AUTOSAVE);
    kept_is_unread = !is_loaded && xm_is_unread();
    if (kept_is_unread)
        app_splash(4 * HZ, ui_tr(ROCKTRACK_KEPT_UNREAD));
    if (!is_loaded)
        return false;
    ui_file_recover(RT_STATE_FILE);
    int fd = rb->open(RT_STATE_FILE, O_RDONLY);
    app.path[0] = 0;
    if (fd >= 0) {
        char line[MAX_PATH + 8];
        int v[8] = { 0 };
        if (rb->read_line(fd, line, sizeof(line)) > 0) {
            const char *p = line;
            for (int i = 0; i < 8 && *p; i++) {
                v[i] = rb->atoi(p);
                while (*p && *p != ' ')
                    p++;
                while (*p == ' ')
                    p++;
            }
        }
        if (rb->read_line(fd, line, sizeof(line)) > 0)
            rb->strlcpy(app.path, line, sizeof(app.path));
        rb->close(fd);
        app.modified = v[0];
        app.view = CLAMP(v[1], 0, VIEW_COUNT - 1);
        app.ord = v[2];
        app.row = v[3];
        app.ch = v[4];
        app.field = v[5];
        app.cur_ins = MAX(1, v[6]);
        app.sline = v[7];
        pattern_clamp();
    }
    return true;
}

/* ---- setup, help, about ---- */

static void apply_cfg(void)
{
    cfg.follow = cfg_follow;
    cfg.decimal = cfg_decimal;
    cfg.smooth = cfg_smooth;
    eng_smooth = cfg.smooth;
    if (cfg.bar % cfg.beat)
        cfg.bar = cfg.beat * 4;
    draw_init(cfg.textsize);
}

/* Touch players have one text size */
#ifdef HAVE_TOUCHSCREEN
#define FIRST_SETUP 1
#else
#define FIRST_SETUP 0
#endif

static void choose_option(const char *title, int *value,
                          const ui_text_id *options, int count)
{
    struct opt_items items[3];

    for (int i = 0; i < count; i++)
        items[i] = (struct opt_items){
            (const unsigned char *)ui_tr(options[i]), -1 };
    rb->set_option(title, value, RB_INT, items, count, NULL);
}

void app_setup_menu(void)
{
#ifndef HAVE_TOUCHSCREEN
    static const ui_text_id sizes[] = { LANG_AUTO, ROCKTRACK_SMALL,
                                        ROCKTRACK_LARGE };
#endif
    static const ui_text_id onoff[] = { LANG_OFF, LANG_ON };
    static const ui_text_id sound[] = { ROCKTRACK_CRISP, ROCKTRACK_SMOOTH };
    static const ui_text_id rownums[] = { ROCKTRACK_HEX, ROCKTRACK_DECIMAL };
    static const ui_text_id entries[] = {
#ifndef HAVE_TOUCHSCREEN
        ROCKTRACK_TEXT_SIZE,
#endif
        ROCKTRACK_FOLLOW_PLAYBACK, ROCKTRACK_EDIT_STEP, ROCKTRACK_SOUND,
        ROCKTRACK_BEAT_EVERY, ROCKTRACK_BAR_EVERY, ROCKTRACK_ROW_NUMBERS,
        ROCKTRACK_NEW_PATTERN_ROWS,
    };
    const char *rows = ui_tr(ROCKTRACK_ROWS);
    int sel = 0;
    bool done = false;
    while (!done) {
        int entry = app_menu(ui_tr(ROCKTRACK_SETUP), entries,
                             ARRAYLEN(entries), &sel);
        const char *title = entry < 0 ? NULL : ui_tr(entries[entry]);
        switch (entry < 0 ? entry : entry + FIRST_SETUP) {
#ifndef HAVE_TOUCHSCREEN
        case 0:
            choose_option(title, &cfg.textsize, sizes, ARRAYLEN(sizes));
            break;
#endif
        case 1:
            choose_option(title, &cfg_follow, onoff, ARRAYLEN(onoff));
            break;
        case 2:
            rb->set_int(title, rows, UNIT_INT, &cfg.editstep, NULL, 1, 0, 16,
                        NULL);
            break;
        case 3:
            choose_option(title, &cfg_smooth, sound, ARRAYLEN(sound));
            break;
        case 4:
            rb->set_int(title, rows, UNIT_INT, &cfg.beat, NULL, 1, 2, 16,
                        NULL);
            break;
        case 5:
            rb->set_int(title, rows, UNIT_INT, &cfg.bar, NULL, cfg.beat,
                        cfg.beat, 64, NULL);
            break;
        case 6:
            choose_option(title, &cfg_decimal, rownums, ARRAYLEN(rownums));
            break;
        case 7:
            rb->set_int(title, rows, UNIT_INT, &cfg.newrows, NULL, 16, 16,
                        256, NULL);
            break;
        default:
            done = true;
            break;
        }
    }
    apply_cfg();
    configfile_save(RT_CONFIG_FILE, config, ARRAYLEN(config), 1);
    app.dirty = true;
}

#ifdef HAVE_LCD_ROUNDED_CORNERS
#define TEXT_MARGIN (LCD_CORNER_RADIUS / 5)
#else
#define TEXT_MARGIN 5
#endif

/* The bytes of the text that go on a line: a '|' ends one, too */
static int line_length(const char *text)
{
    const char *end = rb->strchr(text, '|');
    int fits = rb->font_measurestring(text, rb->strlen(text),
                                      LCD_WIDTH - 2 * TEXT_MARGIN, NULL, NULL,
                                      FONT_UI);

    if (end && end - text <= fits)
        return end - text;
    return text[fits] ? MAX(ui_line_break(text, fits), 1) : fits;
}

struct page_text {
    char **words;               /* for display_text(); NULL: only count them */
    char *copies;
    struct style_text *style;
    int count;
};

static void add_line(struct page_text *page, const char *line, int length)
{
    char *word = page->copies;

    if (page->words) {
        rb->strlcpy(word, line, length + 1);
        if (ui_order_line)
            rb->memmove(word, ui_order_line(word), length);
        page->copies += length + 1;
        page->words[page->count] = word;
        *page->style++ = (struct style_text){
            page->count, ui_mirrored ? TEXT_RIGHT : 0 };
    }
    page->count++;
}

/* Each line is one "word": Chinese has no spaces to find them by */
static void split_lines(struct page_text *page, const char *text)
{
    while (*text) {
        int length = line_length(text);

        if (length > 0)
            add_line(page, text, length);
        text += length;
        if (*text) {
            if (page->words)
                page->words[page->count] = "";
            page->count++;
        }
        if (*text == ' ' || *text == '|')
            text++;
    }
}

static bool show_page(const char *text)
{
    struct page_text page = { 0 };

    split_lines(&page, text);
    char **memory = pool_alloc(page.count * (sizeof(*page.words) +
                                             sizeof(*page.style)) +
                               rb->strlen(text) + page.count);
    if (!memory)
        return false;
    page = (struct page_text){
        .words = memory, .style = (void *)(memory + page.count),
        .copies = (char *)(memory + page.count) +
                  page.count * sizeof(*page.style),
    };
    split_lines(&page, text);
    display_text(page.count, page.words,
                 (struct style_text *)(page.words + page.count), NULL, true);
    pool_free(memory);
    return true;
}

static void show_text(const char *text)
{
    rb->lcd_setfont(FONT_UI);
    bool is_shown = show_page(text);
    rb->lcd_setfont(RT_FONT);
    if (!is_shown)
        app_message(ui_tr(ROCKTRACK_NO_MEMORY));
    app.dirty = true;
}

#ifdef HAVE_TOUCHSCREEN
void app_help(void)
{
    show_text(ui_tr(ROCKTRACK_HELP_TEXT));
}
#else
#if CONFIG_KEYPAD != YP3_PAD
#define WAY_BACK ""
#elif defined(TS17_LARK)
#define WAY_BACK ui_tr(ROCKTRACK_BACK_BY_POWER)
#else
#define WAY_BACK ui_tr(ROCKTRACK_BACK_BY_CHORD)
#endif

/* The help, with how to get back at its end, and what is only for some */
void app_help(void)
{
    const char *help = ui_tr(ROCKTRACK_HELP_TEXT);
    size_t size = rb->strlen(help) + rb->strlen(WAY_BACK) + 2;
#ifdef HAVE_PAD_BUTTONS
    const char *controller = ui_tr(ROCKTRACK_HELP_CONTROLLER);
    size += rb->strlen(controller) + 2;
#else
    const char *controller = NULL;
#endif
    char *text = pool_alloc(size);

    if (!text) {
        app_message(ui_tr(ROCKTRACK_NO_MEMORY));
        return;
    }
    rb->snprintf(text, size, "%s%s%s%s%s", help, WAY_BACK[0] ? " " : "",
                 WAY_BACK, controller ? "||" : "",
                 controller ? controller : "");
    show_text(text);
    pool_free(text);
}
#endif

void app_about(void)
{
    show_text(ui_tr(ROCKTRACK_ABOUT_TEXT));
}

void app_pattern_length(void)
{
    int pat = song.ord[app.ord];
    int rows = song.pat[pat].rows;
    rb->set_int(ui_tr(ROCKTRACK_PATTERN_ROWS), ui_tr(ROCKTRACK_ROWS),
                UNIT_INT, &rows, NULL, 1, 1, MAX_ROWS, NULL);
    if (rows != song.pat[pat].rows) {
        if (!pattern_resize(pat, rows))
            app_message(ui_tr(ROCKTRACK_NO_MEMORY));
        undo_clear();
        pattern_clamp();
        app_changed();
    }
}

#ifndef HAVE_TOUCHSCREEN
static void mute_menu(void)
{
    static const ui_text_id entries[] = {
        ROCKTRACK_MUTE_CHANNEL, ROCKTRACK_SOLO_CHANNEL, ROCKTRACK_UNMUTE_ALL,
    };
    int sel = 0;
    switch (app_menu(ui_tr(LANG_CHANNELS), entries, ARRAYLEN(entries),
                     &sel)) {
    case 0:
        eng_mute[app.ch] = !eng_mute[app.ch];
        break;
    case 1:
        app_solo(app.ch);
        break;
    case 2:
        app_solo(-1);
        break;
    }
    app.dirty = true;
}

void app_more_menu(void)
{
    static const ui_text_id entries[] = {
        ROCKTRACK_SAVE_AS, ROCKTRACK_EXPORT_WAV, ROCKTRACK_EXPORT_MIDI,
        ROCKTRACK_PATTERN_LENGTH, LANG_CHANNELS, ROCKTRACK_NEW_SONG,
        ROCKTRACK_DEMO_SONGS, ROCKTRACK_SETUP, UI_HELP, UI_ABOUT,
    };
    int sel = 0;
    switch (app_menu(ui_tr(ROCKTRACK_MORE), entries, ARRAYLEN(entries),
                     &sel)) {
    case 0: app_save(true); break;
    case 1: app_export_wav(); break;
    case 2: app_export_midi(); break;
    case 3: app_pattern_length(); break;
    case 4: mute_menu(); break;
    case 5: app_new_song(); break;
    case 6: app_demos(); break;
    case 7: app_setup_menu(); break;
    case 8: app_help(); break;
    case 9: app_about(); break;
    }
    app.dirty = true;
}

void app_hub(void)
{
    hub_run();
}
#endif

bool app_new_song(void)
{
    static const ui_text_id kinds[] = {
        ROCKTRACK_CHIP_4, ROCKTRACK_CHIP_8, ROCKTRACK_EMPTY_SONG,
    };
    int sel = 0;
    int r = app_menu(ui_tr(ROCKTRACK_NEW_SONG), kinds, ARRAYLEN(kinds), &sel);
    app.dirty = true;
    if (r < 0 || r > 2)
        return false;
    if (app.modified && app_in_editor &&
        !app_confirm(ui_tr(ROCKTRACK_ASK_NEW),
                     ui_tr(ROCKTRACK_CHANGES_LOST)))
        return false;
    eng_stop();
    song_new(r);
    reset_cursor();
    app.path[0] = 0;
    app.modified = false;
    app.view = VIEW_PATTERN;
    return true;
}

bool app_demos(void)
{
    char path[MAX_PATH];
    rb->strlcpy(path, RT_DEMO_DIR, sizeof(path));
    if (!rb->dir_exists(path)) {
        app_splash(2 * HZ, ui_tr(ROCKTRACK_NO_DEMOS));
        return false;
    }
    if (app.modified && app_in_editor &&
        !app_confirm(ui_tr(ROCKTRACK_ASK_DEMO),
                     ui_tr(ROCKTRACK_CHANGES_LOST)))
        return false;
    if (!app_pick_file(path, sizeof(path), ui_tr(ROCKTRACK_DEMO_SONGS),
                       ".xm.mod.mid"))
        return false;
    return load_any(path);
}

#ifndef HAVE_TOUCHSCREEN
/* ---- the editor loop ---- */

static void draw(void)
{
    switch (app.view) {
    case VIEW_SONG: songview_draw(); break;
    case VIEW_INSTR: instr_draw(); break;
    default: pattern_draw(); break;
    }
    draw_update();
    app.dirty = false;
}

static void handle(const struct ev *ev)
{
    switch (ev->type) {
    case EV_SYS:
        system_event(ev->sys);
        app.dirty = true;
        return;
    case EV_HINT:
        app.hint = true;
        break;
    case EV_MENU:
        app.hint = false;
        app_hub();
        break;
    case EV_LEAVE:
        app.quit = true;
        return;
    case EV_PLAY:
        app_play_toggle();
        break;
    default:
        if (ev->type == EV_MOVE && ev->dir == DIR_LEFT &&
            app.view == VIEW_PATTERN && app.field < 0) {
            app.sline = app.ord;            /* Left from the row numbers */
            app_set_view(VIEW_SONG);
            break;
        }
        app.hint = false;
        switch (app.view) {
        case VIEW_SONG: songview_event(ev); break;
        case VIEW_INSTR: instr_event(ev); break;
        default: pattern_event(ev); break;
        }
        break;
    }
    app.last_key_tick = *rb->current_tick;
    app.dirty = true;
}

static void editor(void)
{
    int last_ord = -1, last_row = -1;
    app_in_editor = true;
    at_poweroff(app_state_save);        /* also from the menus */
    app.quit = false;
    app.dirty = true;
    input_reset();
    while (!app.quit) {
        bool playing = eng_mode() != PLAY_STOP;
        long now = *rb->current_tick;
        if (playing) {
            int o, r;
            eng_pos(&o, &r);
            if (o != last_ord || r != last_row) {
                last_ord = o;
                last_row = r;
                if (cfg.follow && TIME_AFTER(now, app.last_key_tick + 2 * HZ)
                    && !input_select_held()) {
                    if (app.view == VIEW_PATTERN && !app.marking)
                        pattern_follow();
                    else if (app.view == VIEW_SONG)
                        app.sline = o;
                }
                app.dirty = true;
            }
            rb->reset_poweroff_timer();
        }
        bool meters = app_meters_fall();
        if (meters && app.view == VIEW_PATTERN)
            app.dirty = true;
        app_preview_poll(input_select_held());
        if (app.msg[0] && TIME_AFTER(now, app.msg_until)) {
            app.msg[0] = 0;
            app.dirty = true;
        }
        if (app.dirty)
            draw();
        int timeout = playing || meters || preview_on || app.msg[0]
                      ? HZ / 12 : -1;
        struct ev ev;
        while (input_get(&ev, timeout)) {
            handle(&ev);
            if (app.quit)
                break;
            timeout = 0;    /* drain what is queued, then redraw */
        }
    }
    at_poweroff(NULL);
    app_in_editor = false;
}

/* ---- start menu ---- */

static int start_menu(void)
{
    ui_file_recover(RT_AUTOSAVE);
    bool resume = !ui_file_is_missing(RT_AUTOSAVE);
    static const ui_text_id entries[] = {
        ROCKTRACK_RESUME, ROCKTRACK_NEW_SONG, ROCKTRACK_OPEN_SONG,
        ROCKTRACK_DEMO_SONGS, ROCKTRACK_SETUP, UI_HELP, UI_ABOUT,
        LANG_MENU_QUIT,
    };
    int sel = resume ? 0 : 1;
    while (true) {
        int r = app_menu(RT_TITLE, entries, ARRAYLEN(entries), &sel);
        switch (r) {
        case 0:
            if (!resume) {
                app_splash(HZ, ui_tr(ROCKTRACK_NOTHING_TO_RESUME));
                break;
            }
            if (app_resume())
                return 1;
            break;
        case 1:
            if (app_new_song())
                return 1;
            break;
        case 2:
            if (app_open())
                return 1;
            break;
        case 3:
            if (app_demos())
                return 1;
            break;
        case 4:
            app_setup_menu();
            break;
        case 5:
            app_help();
            break;
        case 6:
            app_about();
            break;
        case MENU_ATTACHED_USB:
            app.usb = true;
            return 0;
        default:
            return 0;
        }
    }
}

#endif /* !HAVE_TOUCHSCREEN */

#define OLD_COPY ".tmp"
#define OLD_SONG ".xm" OLD_COPY

/* The path without OLD_COPY of a song that has one */
static bool find_old_copy(char *path, size_t size)
{
    DIR *folder = rb->opendir(RT_SONG_DIR);
    struct dirent *entry;
    bool is_found = false;

    if (!folder)
        return false;
    while (!is_found && (entry = rb->readdir(folder))) {
        int length = rb->snprintf(path, size, RT_SONG_DIR "/%s",
                                  entry->d_name);
        is_found = length < (int)size &&
                   !rb->strcasecmp(path + length + 1 - sizeof(OLD_SONG),
                                   OLD_SONG);
    }
    rb->closedir(folder);
    if (is_found)
        path[rb->strlen(path) + 1 - sizeof(OLD_COPY)] = '\0';
    return is_found;
}

/* Songs that a power cut left under another name */
static void take_over_songs(void)
{
    char path[MAX_PATH];

    ui_saved_take_over(RT_AUTOSAVE, OLD_COPY);
    for (int i = 0; i < 20 && find_old_copy(path, sizeof(path)); i++)
        ui_saved_take_over(path, OLD_COPY);
}

enum plugin_status plugin_start(const void *parameter)
{
#if CONFIG_KEYPAD == YP3_PAD
#ifdef HAVE_KEY_TEXT
    char hint[96];
    rb->snprintf(hint, sizeof(hint), RT_EXIT_HINT, rb->key_text(KEY_TEXT_HOME));
#else
    const char *hint = RT_EXIT_HINT;
#endif
    if (exit_hint(hint))
        return PLUGIN_USB_CONNECTED;
#endif
    size_t asize = 0, bsize = 0;
    rocktrack_texts.load(&rocktrack_texts);
    void *a = ui_plugin_memory(&asize);
    rb->audio_stop();
    void *b = rb->plugin_get_audio_buffer(&bsize);
    pool_init(a, asize, b, bsize);

    take_over_songs();
    configfile_load(RT_CONFIG_FILE, config, ARRAYLEN(config), 1);
    apply_cfg();
    eng_init();
    song_new(0);
    reset_cursor();
    eng_open();
    backlight_ignore_timeout();

    bool direct = parameter && load_any(parameter);
#ifdef HAVE_TOUCHSCREEN
    enum plugin_status status = touch_run(direct);
#else
    while (direct || start_menu()) {
        direct = false;
        editor();
        eng_stop();
        app_state_save();
        if (app.usb)
            break;
    }
    enum plugin_status status = app.usb ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
#endif
    eng_close();
    backlight_use_settings();
    configfile_save(RT_CONFIG_FILE, config, ARRAYLEN(config), 1);
    return status;
}
