/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2006 Jonathan Gordon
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
#include "lib/playback_control.h"


#ifdef HAVE_PLUGIN_REPAIRS
#include "lib/ui/ui_files.h"
#endif
#ifdef HAVE_MODERN_PLUGINS
#include "lang.h"
#include "plugintexts/text_editor.h"
#include "plugintexts/text_editor_english.h"
#endif

#if defined(DEBUG) || defined(SIMULATOR)
    #define logf(...) rb->debugf(__VA_ARGS__); rb->debugf("\n")
#elif defined(ROCKBOX_HAS_LOGF)
    #define logf rb->logf
#else
    #define logf(...) do { } while(0)
#endif

#define MAX_LINE_LEN 2048


static unsigned char *buffer;
static size_t buffer_size;
static size_t char_count = 0;
static int line_count = 0;
static int last_action_line = 0;
static int last_char_index = 0;
static bool audio_buf = false;

static char temp_line[MAX_LINE_LEN];
static char copy_buffer[MAX_LINE_LEN];
static char filename[MAX_PATH];
static char eol[3];
static bool newfile;
static struct gui_synclist lists;

#ifdef HAVE_TOUCHSCREEN
#define HOW_TO_BEGIN "Tap here to write"
#else
#define HOW_TO_BEGIN "Press Select to write"
#endif

#ifdef HAVE_MODERN_PLUGINS
/* The texts in the player's language, from lang/text_editor. They lie at the
 * end of the plugin buffer; the text that is edited has the rest. */
#define TEXT(id, english) ui_tr(id)
#define ENTRY(id, english) id
#define TEXT_MENU(name, title, ...) \
    static const ui_text_id name[] = { title, __VA_ARGS__ }
#define run_menu(name) run_text_menu(name, ARRAYLEN(name))

/* The title, then the entries */
static int run_text_menu(const ui_text_id *ids, int texts)
{
    enum { MOST_ENTRIES = 8 };
    const int count = texts - 1;
    const char *entries[MOST_ENTRIES];
    const struct menu_callback_with_desc title = {
        NULL, (unsigned char *)ui_tr(ids[0]), Icon_NOICON
    };
    const struct menu_item_ex menu = {
        MT_RETURN_ID | MENU_HAS_DESC | MENU_ITEM_COUNT(count),
        { .strings = entries }, { .callback_and_desc = &title }
    };

    ui_tr_all(entries, ids + 1, count);
    return rb->do_menu(&menu, NULL, NULL, false);
}

static void *get_buffer(size_t *size)
{
    text_editor_texts.load(&text_editor_texts);
    return ui_plugin_memory(size);
}

/* A file that fits only without the translation: rather that in English than
 * the file not opened */
static void make_room(size_t needed)
{
    size_t size;
    void *whole_buffer = rb->plugin_get_buffer(&size);

    if (buffer_size > needed || size <= needed)
        return;
    ui_texts_use_english(true);
    buffer = whole_buffer;
    buffer_size = size;
}
#else
#define TEXT(id, english) english
#define ENTRY(id, english) english
#define TEXT_MENU(name, title, ...) \
    MENUITEM_STRINGLIST(name, title, NULL, __VA_ARGS__)
#define run_menu(name) rb->do_menu(&name, NULL, NULL, false)
#define ui_tr(id) rb->str(id)           /* Rockbox's own */
#define ui_tr_id(id) ID2P(id)
#define get_buffer(size) rb->plugin_get_buffer(size)
#define make_room(needed) do { } while (0)
#endif

#define ACTION_INSERT 0
#define ACTION_GET    1
#define ACTION_REMOVE 2
#define ACTION_UPDATE 3
#define ACTION_CONCAT 4

static void cpuboost(int onoff)
{
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost((onoff == 1) ? true : false);
#else
    (void)onoff;
#endif
}

static char* _do_action(int action, char* str, int line)
{
    int len, lennew;
    int i=0,c=0;
#ifdef HAVE_PLUGIN_REPAIRS
    /* No such line, as in an empty document: upstream's checks below let the
     * line after the last one through, and move -1 bytes */
    if (line >= line_count && (action == ACTION_REMOVE
                               || action == ACTION_UPDATE
                               || action == ACTION_CONCAT))
        return NULL;
#endif
    if (line>=last_action_line)
    {
        i = last_action_line;
        c = last_char_index;
    }
    while (i<line && i<line_count)
    {
        c += rb->strlen(&buffer[c])+1;
        i++;
    }
    switch (action)
    {
        case ACTION_INSERT:
            len = rb->strlen(str)+1;
            if ( char_count+ len > buffer_size )
                return NULL;
            rb->memmove(&buffer[c+len],&buffer[c],char_count-c);
            rb->strcpy(&buffer[c],str);
            char_count += len;
            line_count++;
            break;
        case ACTION_GET:
            if (line > line_count)
                return &buffer[0];
            break;
        case ACTION_REMOVE:
            if (line > line_count)
                return NULL;
            len = rb->strlen(&buffer[c])+1;
            rb->memmove(&buffer[c],&buffer[c+len],char_count-c-len);
            char_count -= len;
            line_count--;
            break;
        case ACTION_UPDATE:
            if (line > line_count)
                return NULL;
            len = rb->strlen(&buffer[c])+1;
            lennew = rb->strlen(str)+1;
            if ( char_count+ lennew-len > buffer_size )
                return NULL;
            rb->memmove(&buffer[c+lennew],&buffer[c+len],char_count-c-len);
            rb->strcpy(&buffer[c],str);
            char_count += lennew-len;
            break;
        case ACTION_CONCAT:
            if (line > line_count)
                return NULL;
            rb->memmove(&buffer[c-1],&buffer[c],char_count-c);
            char_count--;
            line_count--;
            break;
        default:
            return NULL;
    }
    last_action_line = i;
    last_char_index = c;
    return &buffer[c];
}

static char* do_action(int action, char* str, int line)
{
    char *r;
    cpuboost(1);
    r = _do_action(action,str,line);
    cpuboost(0);
    return r;
}

static const char* list_get_name_cb(int selected_item, void* data,
                                    char* buf, size_t buf_len)
{
    (void)data;
#ifdef HAVE_PLUGIN_REPAIRS
    if (!line_count)
    {
        rb->strlcpy(buf, TEXT(TEXT_EDITOR_BEGIN, HOW_TO_BEGIN), buf_len);
        return buf;
    }
#endif
    char *b = do_action(ACTION_GET, 0, selected_item);
    /* strlcpy(dst, src, siz) returns strlen(src) */
    if (rb->strlcpy(buf, b, buf_len) >= buf_len)
    {
        rb->strcpy(&buf[buf_len-10], " ...");
    }
    return buf;
}

static void get_eol_string(char* fn)
{
    int fd;
    char t;

    /* assume LF first */
    rb->strcpy(eol,"\n");

    if (!fn || !fn[0])
        return;
    fd = rb->open(fn,O_RDONLY);
    if (fd<0)
        return;

    while (1)
    {
#ifdef HAVE_PLUGIN_REPAIRS
        /* -1 when the card fails: that would go on for ever */
        if (rb->read(fd,&t,1) != 1 || t == '\n')
#else
        if (!rb->read(fd,&t,1) || t == '\n')
#endif
        {
            break;
        }
        if (t == '\r')
        {
            if (rb->read(fd,&t,1) && t=='\n')
                rb->strcpy(eol,"\r\n");
            else
                rb->strcpy(eol,"\r");
            break;
        }
    }
    rb->close(fd);
    return;
}

#ifdef HAVE_PLUGIN_REPAIRS
/* false: the file on the card is as it was, unless the card has a fault */
static bool save_lines(void)
{
    if (!ui_file_recover(filename) || !ui_file_begin(filename))
        return false;
    for (int i = 0; i < line_count; i++)
    {
        const char *line = do_action(ACTION_GET, 0, i);

        ui_file_write(line, rb->strlen(line));
        if (i < line_count - 1)     /* No EOL for last item */
            ui_file_write(eol, rb->strlen(eol));
    }
    return ui_file_finish(true) == UI_FILE_SAVED;
}
#endif

static bool save_changes(int overwrite)
{
#ifndef HAVE_PLUGIN_REPAIRS
    int fd;
    int i;
#endif

    if (newfile || !overwrite)
    {
        if(rb->kbd_input(filename,MAX_PATH, NULL) < 0)
        {
            newfile = true;
            return false;
        }
    }

#ifdef HAVE_PLUGIN_REPAIRS
    cpuboost(1);
    const bool is_saved = save_lines();
    cpuboost(0);
    if (!is_saved)
#else
    fd = rb->open(filename,O_WRONLY|O_CREAT|O_TRUNC, 0666);
    if (fd < 0)
#endif
    {
        newfile = true;
        rb->splash(HZ*2, TEXT(TEXT_EDITOR_NOT_SAVED, "Changes NOT saved"));
        return false;
    }

    rb->lcd_clear_display();

#ifndef HAVE_PLUGIN_REPAIRS
    cpuboost(1);
    for (i=0;i<line_count - 1;i++)
    {
        rb->fdprintf(fd,"%s%s", do_action(ACTION_GET, 0, i), eol);
    }
    if (line_count > 0)  /* No EOL for last item */
        rb->fdprintf(fd,"%s", do_action(ACTION_GET, 0, line_count - 1));
    cpuboost(0);

    rb->close(fd);
#endif

    if (newfile || !overwrite)
        /* current directory may have changed */
        rb->reload_directory();

    newfile = false;
    return true;
}

static int row_count(void)
{
#ifdef HAVE_PLUGIN_REPAIRS
    return MAX(line_count, 1);  /* without a line, one says what to do */
#else
    return line_count;
#endif
}

static void setup_lists(struct gui_synclist *lists, int sel)
{
    rb->gui_synclist_init(lists,list_get_name_cb,0, false, 1, NULL);
    rb->gui_synclist_set_nb_items(lists,row_count());
    rb->gui_synclist_select_item(lists, sel);
    rb->gui_synclist_draw(lists);
}

enum {
    MENU_RET_SAVE = -1,
    MENU_RET_NO_UPDATE,
    MENU_RET_UPDATE,
};
static int do_item_menu(int cur_sel)
{
    int ret = MENU_RET_NO_UPDATE;
    TEXT_MENU(menu, ENTRY(TEXT_EDITOR_LINE_OPTIONS, "Line Options"),
              ENTRY(TEXT_EDITOR_FIND, "Find"),
              ENTRY(TEXT_EDITOR_CUT, "Cut/Delete"),
              ENTRY(LANG_COPY, "Copy"),
              ENTRY(TEXT_EDITOR_INSERT_ABOVE, "Insert Above"),
              ENTRY(TEXT_EDITOR_INSERT_BELOW, "Insert Below"),
              ENTRY(TEXT_EDITOR_JOIN_ABOVE, "Concat To Above"),
              ENTRY(LANG_SAVE, "Save"),
              ENTRY(LANG_PLAYBACK_CONTROL, "Playback Control"));

    switch (run_menu(menu))
    {
        case 0: /* find*/
        {
            static char find_str[32] = "";
            if (rb->kbd_input(find_str, sizeof(find_str), NULL) != 0)
                break;

            unsigned long last_tick;
            int i = rb->gui_synclist_get_sel_pos(&lists) + 1;
            rb->gui_synclist_draw(&lists);

            rb->splash_progress_set_delay(HZ / 2); /* wait 1/2 sec before progress */
            last_tick = *(rb->current_tick) + HZ/4;

            cpuboost(1);

            for(; i < line_count; i++)
            {
                char *t = _do_action(ACTION_GET, 0, i);
                //logf("find '%s' ln %d %s\n", find_str, i, t);

                if (TIME_AFTER(*(rb->current_tick), last_tick + HZ/4))
                {
                    rb->splash_progress(i, line_count - i,
                                    "%s (%s)", ui_tr(LANG_SEARCH), ui_tr(LANG_OFF_ABORT));
                    if (rb->action_userabort(TIMEOUT_NOBLOCK))
                        break;
                    last_tick = *(rb->current_tick);
                }

                if (rb->strcasestr(t, find_str) != NULL)
                {
                    logf("found '%s' @ ln %d\n'%s'\n", find_str, i, t);
                    break;
                }
            }
            cpuboost(0);
            if (i >= line_count)
                rb->splash(HZ * 2, ui_tr_id(LANG_FAILED));
            else
                rb->gui_synclist_select_item(&lists, i);
            break;
        }
        case 1: /* cut */
#ifdef HAVE_PLUGIN_REPAIRS
            if (!line_count)
                break;
#endif
            rb->strlcpy(copy_buffer, do_action(ACTION_GET, 0, cur_sel),
                        MAX_LINE_LEN);
            do_action(ACTION_REMOVE, 0, cur_sel);
            ret = MENU_RET_UPDATE;
        break;
        case 2: /* copy */
#ifdef HAVE_PLUGIN_REPAIRS
            if (!line_count)
                break;
#endif
            rb->strlcpy(copy_buffer, do_action(ACTION_GET, 0, cur_sel),
                        MAX_LINE_LEN);
            ret = MENU_RET_NO_UPDATE;
        break;
        case 3: /* insert above */
            if (!rb->kbd_input(copy_buffer,MAX_LINE_LEN, NULL))
            {
                do_action(ACTION_INSERT,copy_buffer,cur_sel);
                copy_buffer[0]='\0';
                ret = MENU_RET_UPDATE;
            }
        break;
        case 4: /* insert below */
            if (!rb->kbd_input(copy_buffer,MAX_LINE_LEN, NULL))
            {
                do_action(ACTION_INSERT,copy_buffer,cur_sel+1);
                copy_buffer[0]='\0';
                ret = MENU_RET_UPDATE;
            }
        break;
        case 5: /* cat to above */
            if (cur_sel>0)
            {
                do_action(ACTION_CONCAT,0,cur_sel);
                ret = MENU_RET_UPDATE;
            }
        break;
        case 6: /* save */
            ret = MENU_RET_SAVE;
        break;
        case 7: /* playback menu */
            if (!audio_buf)
                playback_control(NULL);
            else
                rb->splash(HZ, TEXT(LANG_CANNOT_RESTART_PLAYBACK,
                                    "Cannot restart playback"));
            ret = MENU_RET_NO_UPDATE;
        break;
        default:
            ret = MENU_RET_NO_UPDATE;
        break;
    }
    return ret;
}

#ifdef HAVE_LCD_COLOR

#define hex2dec(c) (((c) >= '0' && ((c) <= '9')) ? (toupper(c)) - '0' : \
                                                   (toupper(c)) - 'A' + 10)

static int my_hex_to_rgb(const char* hex, int* color)
{   int ok = 1;
    int i;
    int red, green, blue;

    if (rb->strlen(hex) == 6) {
        for (i=0; i < 6; i++ ) {
            if (!isxdigit(hex[i])) {
                ok=0;
                break;
            }
        }

        if (ok) {
            red = (hex2dec(hex[0]) << 4) | hex2dec(hex[1]);
            green = (hex2dec(hex[2]) << 4) | hex2dec(hex[3]);
            blue = (hex2dec(hex[4]) << 4) | hex2dec(hex[5]);
            *color = LCD_RGBPACK(red,green,blue);
            return 0;
        }
    }

    return -1;
}
#endif /* HAVE_LCD_COLOR */

/* this is the plugin entry point */
enum plugin_status plugin_start(const void* parameter)
{
    int fd;

    bool exit = false;
    int button;
    bool changed = false;
    int cur_sel=0;
#ifdef HAVE_LCD_COLOR
    bool edit_colors_file = false;
#endif

    copy_buffer[0]='\0';

#if LCD_DEPTH > 1
    rb->lcd_set_backdrop(NULL);
#endif
    buffer = get_buffer(&buffer_size);


    cpuboost(1);

    if (parameter)
    {
#ifdef HAVE_LCD_COLOR
        char *c = NULL;
#endif
        rb->strlcpy(filename, (char*)parameter, MAX_PATH);
#ifdef HAVE_PLUGIN_REPAIRS
        /* a save that was cut off is completed or forgotten first */
        if (ui_file_try_recover(filename) == UI_FILE_INCOMPLETE)
        {
            rb->splash(HZ*4, TEXT(TEXT_EDITOR_CARD_FAULT,
                                  "Card fault: check it on a computer"));
            return PLUGIN_ERROR;
        }
#endif
        get_eol_string(filename);
        fd = rb->open(filename,O_RDONLY);
        if (fd<0)
        {
            rb->splashf(HZ*2, TEXT(TEXT_EDITOR_CANT_OPEN,
                                   "Couldnt open file: %s"), filename);
            return PLUGIN_ERROR;
        }
#ifdef HAVE_LCD_COLOR
        c = rb->strrchr(filename, '.');
        if (c && !rb->strcmp(c, ".colours"))
            edit_colors_file = true;
#endif
        make_room((size_t)rb->ffilesize(fd) + 0x400);
        if (buffer_size <= (size_t)rb->ffilesize(fd) + 0x400)
        {
            buffer = rb->plugin_get_audio_buffer(&buffer_size);
            audio_buf = true;
        }
        /* read in the file */
#ifdef HAVE_PLUGIN_REPAIRS
        int length;
        while ((length = rb->read_line(fd,temp_line,MAX_LINE_LEN)) > 0)
#else
        while (rb->read_line(fd,temp_line,MAX_LINE_LEN) > 0)
#endif
        {
            if (!do_action(ACTION_INSERT,temp_line,line_count))
            {
                rb->splashf(HZ*2, TEXT(TEXT_EDITOR_CANT_READ,
                                       "Error reading file: %s"),
                            (char*)parameter);
                rb->close(fd);
                return PLUGIN_ERROR;
            }
        }
        rb->close(fd);
#ifdef HAVE_PLUGIN_REPAIRS
        if (length < 0)         /* a save would lose the rest */
        {
            rb->splashf(HZ*2, TEXT(TEXT_EDITOR_CANT_READ,
                                   "Error reading file: %s"),
                        (char*)parameter);
            return PLUGIN_ERROR;
        }
#endif
        newfile = false;
    }
    else
    {
        rb->strcpy(filename,"/");
        rb->strcpy(eol,"\n");
        newfile = true;
    }


    cpuboost(0);

#ifdef HAVE_TOUCH_GESTURES
    /* the theme's header: Back, the line's menu, and the swipe for Home */
    rb->viewportmanager_theme_enable(SCREEN_MAIN, true, NULL);
#endif
    /* now dump it in the list */
    setup_lists(&lists,0);
#ifdef HAVE_PLUGIN_REPAIRS
    rb->gui_synclist_set_title(&lists, newfile ?
                               TEXT(TEXT_EDITOR_NAME, "Text Editor") :
                               rb->strrchr(filename, '/') + 1, NOICON);
#endif
    rb->lcd_update();
#ifdef HAVE_TOUCH_FLING
    /* taps on the lines, not the button grid */
    rb->touchscreen_set_mode(rb->global_settings->touch_mode);
#endif
#ifdef HAVE_PLUGIN_REPAIRS
    bool begins = newfile;
#endif
    while (!exit)
    {
        rb->gui_synclist_draw(&lists);
        cur_sel = rb->gui_synclist_get_sel_pos(&lists);
#ifdef HAVE_PLUGIN_REPAIRS
        if (begins)
        {
            begins = false;
            button = ACTION_STD_OK;     /* the keyboard */
        }
        else
#endif
        button = rb->get_action(CONTEXT_LIST,TIMEOUT_BLOCK);
        if (rb->gui_synclist_do_button(&lists, &button))
            continue;
#ifdef HAVE_TOUCH_FLING
        cur_sel = rb->gui_synclist_get_sel_pos(&lists); /* a quick tap's own row */
#endif
        switch (button)
        {
            case ACTION_STD_OK:
            {
                if (line_count)
                    rb->strlcpy(temp_line, do_action(ACTION_GET, 0, cur_sel),
                                MAX_LINE_LEN);
#ifdef HAVE_LCD_COLOR
                if (edit_colors_file && line_count)
                {
                    char *name = temp_line, *value = NULL;
                    char extension[16];
                    int color, old_color;
                    bool temp_changed = false;

                    TEXT_MENU(menu, ENTRY(TEXT_EDITOR_EDIT_WHAT, "Edit What?"),
                              ENTRY(TEXT_EDITOR_EXTENSION, "Extension"),
                              ENTRY(TEXT_EDITOR_COLOUR, "Colour"));

                    rb->settings_parseline(temp_line, &name, &value);
                    rb->strlcpy(extension, name, sizeof(extension));
                    if (value)
                        my_hex_to_rgb(value, &color);
                    else
                        color = 0;

                    switch (run_menu(menu))
                    {
                        case 0:
                            temp_changed = !rb->kbd_input(extension, sizeof(extension), NULL);
                            break;
                        case 1:
                            old_color = color;
                            rb->set_color(rb->screens[SCREEN_MAIN], name, &color, -1);
                            temp_changed = (value == NULL) || (color != old_color);
                            break;
                    }

                    if (temp_changed)
                    {
                        rb->snprintf(temp_line, MAX_LINE_LEN, "%s: %02X%02X%02X",
                                     extension, RGB_UNPACK_RED(color),
                                     RGB_UNPACK_GREEN(color),
                                     RGB_UNPACK_BLUE(color));
                        do_action(ACTION_UPDATE, temp_line, cur_sel);
                        changed = true;
                    }
                }
                else
#endif
                if (!rb->kbd_input(temp_line,MAX_LINE_LEN, NULL))
                {
                    if (line_count)
                        do_action(ACTION_UPDATE,temp_line,cur_sel);
                    else
                        do_action(ACTION_INSERT,temp_line,cur_sel);
                    changed = true;
                }
            }
            break;
            case ACTION_STD_CONTEXT:
/* These targets have unintuitive STD_MENU keymaps, so we use context keymap instead;
   We don't need the "delete line" action, since this can be done via the menu. */
#if (CONFIG_KEYPAD != SAMSUNG_YH92X_PAD) && (CONFIG_KEYPAD != SAMSUNG_YH820_PAD) && \
    !defined(HAVE_TOUCH_GESTURES) /* STD_MENU is Home there */
                if (!line_count) break;
                rb->strlcpy(copy_buffer, do_action(ACTION_GET, 0, cur_sel),
                            MAX_LINE_LEN);
                do_action(ACTION_REMOVE, 0, cur_sel);
                changed = true;
            break;
            case ACTION_STD_MENU:
#endif
            {
                rb->gui_synclist_scroll_stop(&lists);
                /* do the item menu */
                switch (do_item_menu(cur_sel))
                {
                    case MENU_RET_SAVE:
                        if(save_changes(1))
                            changed = false;
                    break;
                    case MENU_RET_UPDATE:
                        changed = true;
                    break;
                    case MENU_RET_NO_UPDATE:
                    break;
                }
            }
            break;
#ifdef HAVE_TOUCH_GESTURES
            case ACTION_STD_MENU:
#endif
            case ACTION_STD_CANCEL:
                if (changed)
                {
                    rb->gui_synclist_scroll_stop(&lists);
                    TEXT_MENU(menu, ENTRY(TEXT_EDITOR_NAME, "Text Editor"),
                              ENTRY(TEXT_EDITOR_RETURN, "Return"),
                              ENTRY(LANG_PLAYBACK_CONTROL, "Playback Control"),
                              ENTRY(TEXT_EDITOR_SAVE_CHANGES, "Save Changes"),
                              ENTRY(TEXT_EDITOR_SAVE_AS, "Save As..."),
                              ENTRY(LANG_SAVE_EXIT, "Save and Exit"),
                              ENTRY(TEXT_EDITOR_IGNORE,
                                    "Ignore Changes and Exit"));
                    switch (run_menu(menu))
                    {
                        case 0:
                        break;
                        case 1:
                            if (!audio_buf)
                                playback_control(NULL);
                            else
                                rb->splash(HZ, TEXT(LANG_CANNOT_RESTART_PLAYBACK,
                                                    "Cannot restart playback"));
                        break;
                        case 2: //save to disk
                            if(save_changes(1))
                                changed = 0;
                        break;
                        case 3:
                            if(save_changes(0))
                                changed = 0;
                        break;
                        case 4:
                            if(save_changes(1))
                                exit=1;
                        break;
                        case 5:
                            exit=1;
                        break;
                    }
                }
                else exit=1;
            break;
        }
        rb->gui_synclist_set_nb_items(&lists,row_count());
        if(line_count > 0 && line_count <= cur_sel)
            rb->gui_synclist_select_item(&lists,line_count-1);
    }
#ifdef HAVE_TOUCH_GESTURES
    rb->viewportmanager_theme_undo(SCREEN_MAIN, false);
    if (button == ACTION_STD_MENU)
        return PLUGIN_GOTO_ROOT;
#endif
    return PLUGIN_OK;
}
