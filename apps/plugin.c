/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2002 Björn Stenberg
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
#define DIRFUNCTIONS_DEFINED
#define FILEFUNCTIONS_DEFINED
#include "plugin.h"
#ifdef HAVE_BT_REMOTE
#include "bluetooth_policy.h"
#endif
#include "open_plugin.h"
#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include "debug.h"
#include "i2c.h"
#include "lang.h"
#include "led.h"
#include "keyboard.h"
#include "backlight.h"
#include "sound_menu.h"
#include "mp3data.h"
#include "powermgmt.h"
#include "splash.h"
#include "plugin_canvas.h"
#include "logf.h"
#include "option_select.h"
#include "talk.h"
#include "version.h"
#include "storage.h"
#include "pcmbuf.h"
#include "errno.h"
#include "diacritic.h"
#include "pathfuncs.h"
#include "load_code.h"
#include "file.h"
#include "core_keymap.h"
#include "language.h"
#include "statusbar-skinned.h"
#include "skin_engine/skin_engine.h"
#include "panic.h"
#ifdef HAVE_GAMEPAD_GAMES
#include "bluetooth.h"
#endif
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
#include "codec_thread.h"
#include "module_arena.h"
#endif
#include "devlog.h"
#ifdef YP3_SL6801
#include "board-yp3.h"
#endif

#if CONFIG_CHARGING
#include "power.h"
#endif

#include "scrollbar.h"
#include "peakmeter.h"
#include "bmp.h"
#include "bidi.h"

#ifdef USB_ENABLE_HID
#include "usbstack/usb_hid.h"
#endif

#ifdef USB_ENABLE_AUDIO
#include "usbstack/usb_audio.h"
#endif

#if defined(IRIVER_H100_SERIES) || defined(IRIVER_H300_SERIES)
#include "system-iriver.h"
#endif

#define WRAPPER(_x_) _x_ ## _wrapper

#if (CONFIG_PLATFORM & PLATFORM_HOSTED)
static unsigned char pluginbuf[PLUGIN_BUFFER_SIZE];
void sim_lcd_ex_init(unsigned long (*getpixel)(int, int));
void sim_lcd_ex_update_rect(int x, int y, int width, int height);
#else
extern unsigned char pluginbuf[];
#include "bitswap.h"
#endif

/* for actual plugins only, not for codecs */
static int  plugin_size = 0;
static int (*pfn_tsr_exit)(bool reenter) = NULL; /* TSR exit callback */
static char current_plugin[MAX_PATH];
/* NULL if no plugin is loaded, otherwise the handle that lc_open() returned */
static void *current_plugin_handle;

char *plugin_get_current_filename(void);

static void* plugin_get_audio_buffer(size_t *buffer_size);
static void plugin_release_audio_buffer(void);
static void plugin_tsr(int (*exit_callback)(bool));

extern struct battery_tables_t device_battery_tables; /* powermgmt.c */

#ifdef HAVE_ALBUMART_CACHE
#include "recorder/albumart_cache.h"
#endif

#ifdef HAVE_PLUGIN_CHECK_OPEN_CLOSE
/* File handle leak prophylaxis */
#include "bitarray.h"
#include "file_internal.h" /* for MAX_OPEN_FILES */
#ifdef HAVE_TOUCH_GESTURES
#include "gui/transition.h"
#endif
#include "plugin_lock.h"

#define PCOC_WRAPPER(_x_)   WRAPPER(_x_)

BITARRAY_TYPE_DECLARE(plugin_check_open_close_bitmap_t, open_files_bitmap,
                      MAX_OPEN_FILES)

static plugin_check_open_close_bitmap_t open_files_bitmap;

static void plugin_check_open_close__enter(void)
{
    if (!current_plugin_handle)
        open_files_bitmap_clear(&open_files_bitmap);
}

static void plugin_check_open_close__open(int fildes)
{
    if (fildes >= 0)
        open_files_bitmap_set_bit(&open_files_bitmap, fildes);
}

static void plugin_check_open_close__close(int fildes)
{
    if (fildes < 0)
        return;

    if (!open_files_bitmap_test_bit(&open_files_bitmap, fildes))
    {
        logf("double close from plugin");
    }

    open_files_bitmap_clear_bit(&open_files_bitmap, fildes);
}

static int WRAPPER(open)(const char *path, int oflag, ...)
{
    int fildes = FS_PREFIX(open)(path, oflag __OPEN_MODE_ARG);
    plugin_check_open_close__open(fildes);
    return fildes;
}

static int WRAPPER(creat)(const char *path, mode_t mode)
{
    int fildes = FS_PREFIX(creat)(path __CREAT_MODE_ARG);
    plugin_check_open_close__open(fildes);
    return fildes;
    (void)mode;
}

static int WRAPPER(close)(int fildes)
{
    int rc = FS_PREFIX(close)(fildes);
    if (rc >= 0)
        plugin_check_open_close__close(fildes);

    return rc;
}

static void plugin_check_open_close__exit(void)
{
    if (current_plugin_handle)
        return;

    if (open_files_bitmap_is_clear(&open_files_bitmap))
        return;

    logf("Plugin '%s' leaks file handles", current_plugin);
    dev_msg("plugin", "%s leaks file handles", current_plugin);

    static const char *lines[] =
        { ID2P(LANG_PLUGIN_ERROR), "#leak-file-handles" };
    static const struct text_message message = { lines, 2 };
    button_clear_queue(); /* Empty the keyboard buffer */
    gui_syncyesno_run(&message, NULL, NULL);

    FOR_EACH_BITARRAY_SET_BIT(&open_files_bitmap, fildes)
        WRAPPER(close)(fildes);
}

#else /* !HAVE_PLUGIN_CHECK_OPEN_CLOSE */

#define PCOC_WRAPPER(_x_) FS_PREFIX(_x_)
#define plugin_check_open_close__enter()
#define plugin_check_open_close__exit()

#endif /* HAVE_PLUGIN_CHECK_OPEN_CLOSE */

#ifdef HAVE_LCD_PALETTE
/* The core's screens show in the theme's palette, a plugin's in its own */
static bool palette_is_plugins;
static fb_data plugin_palette[LCD_PALETTE_COLORS];
static int core_screens;        /* that are open, one from another */
static bool plugins_before;     /* whose palette the first of them found */

static void use_palette(bool plugins)
{
    if (plugins == palette_is_plugins)
        return;
    palette_is_plugins = plugins;
    /* the rest of a line would come out in the new colours */
    lcd_scroll_stop();
    if (plugins)
        lcd_restore_palette(plugin_palette);
    else
        settings_apply_palette();
}

static void core_screen_begin(void)
{
    if (core_screens++)
        return;
    plugins_before = palette_is_plugins;
    use_palette(false);
}

static void core_screen_end(void)
{
    if (!--core_screens)
        use_palette(plugins_before);
}

static void plugin_set_palette(const fb_data *colors, int count)
{
    lcd_set_palette(colors, count);
    lcd_save_palette(plugin_palette);
    palette_is_plugins = true;
    if (core_screens)           /* a menu's callback: it is for afterwards */
    {
        plugins_before = true;
        use_palette(false);
    }
}

/* What a plugin starts with: the default colours, and of the theme's only
 * the main ones, for menus. A theme's palette may be shades of one colour. */
static void set_default_plugin_palette(void)
{
    fb_data colors[5] = { LCD_BLACK, LCD_WHITE };
    int count = 2;
    for (int i = 0; i < MIN(global_settings.lcd_palette.count, 3); i++)
        colors[count++] = global_settings.lcd_palette.colors[i];
    plugin_set_palette(colors, count);
}
#else
static inline void core_screen_begin(void) { }
static inline void core_screen_end(void) { }
#endif /* HAVE_LCD_PALETTE */

#ifdef HAVE_MODERN_PLUGINS
/* volume_size() without its types, which some plugins have names of their
 * own for */
static void plugin_card_space(unsigned long *total_kib,
                              unsigned long *free_kib)
{
    sector_t total = 0, free = 0;

    volume_size(IF_MV(0,) &total, &free);
    *total_kib = total;
    *free_kib = free;
}
#endif

#ifdef HAVE_UI_TRANSITIONS
/* A plugin that waits for a button has drawn its screen: a change its menu
 * prepared runs now, as in get_action(). Else the panel keeps the menu while
 * the change is held, and what a game draws once in that time is lost.
 * A swipe drawn along in that menu waits for its release: once the plugin has
 * read that, or no finger is left, the next menu takes the first tap. */
static long plugin_button(long button)
{
    if (button == BUTTON_NONE ? button_status() == BUTTON_NONE
                              : !(button & SYS_EVENT) && (button & BUTTON_REL))
        action_release_passed();
    return button;
}

#else
static inline long plugin_button(long button) { return button; }
#endif

#ifdef HAVE_KEYLOCK_SCREEN_OFF
#define BUTTON_READ plugin_lock_button_get
#define get_action plugin_get_action
#define get_custom_action plugin_get_custom_action
#define button_clear_queue plugin_lock_clear_queue

static int plugin_button_status(void)
{
    return plugin_lock_status(button_status());
}
#ifdef HAVE_BUTTON_DATA
static int plugin_button_status_wdata(int *pdata)
{
    return plugin_lock_status(button_status_wdata(pdata));
}
#endif
#ifdef HAVE_ONSCREEN_PAD
static unsigned plugin_pad_held(void)
{
    return is_keys_locked() ? 0 : onscreen_pad_held();
}
#define onscreen_pad_held plugin_pad_held
#endif
#define button_status plugin_button_status
#define button_status_wdata plugin_button_status_wdata
#else
#define BUTTON_READ button_get_w_tmo
#endif

#if defined(HAVE_UI_TRANSITIONS) || defined(HAVE_KEYLOCK_SCREEN_OFF)
static long plugin_button_get_w_tmo(int ticks)
{
#ifdef HAVE_UI_TRANSITIONS
    transition_commit();
#endif
    return plugin_button(BUTTON_READ(ticks));
}

static long plugin_button_get(bool block)
{
    return plugin_button_get_w_tmo(block ? TIMEOUT_BLOCK : TIMEOUT_NOBLOCK);
}
#endif

#if defined(HAVE_PLUGIN_CANVAS) || defined(HAVE_LCD_PALETTE)
/* A screen of the core's own has the whole panel, and the theme's palette */
#define CORE_SCREEN(function) panel_##function
#define SCREEN_VOID(function, parameters, arguments) \
    static void panel_##function parameters \
    { \
        plugin_canvas_pause(); \
        core_screen_begin(); \
        function arguments; \
        core_screen_end(); \
        plugin_canvas_resume(); \
    }
#define SCREEN(type, function, parameters, arguments) \
    static type panel_##function parameters \
    { \
        plugin_canvas_pause(); \
        core_screen_begin(); \
        type result = function arguments; \
        core_screen_end(); \
        plugin_canvas_resume(); \
        return result; \
    }

#ifdef HAVE_PLUGIN_CANVAS
/* The same for lists that a plugin draws, and what comes up over its own
 * picture: that keeps its colours */
#define ON_PANEL(function) panel_##function
#define PANEL_VOID(function, parameters, arguments) \
    static void panel_##function parameters \
    { \
        plugin_canvas_pause(); \
        function arguments; \
        plugin_canvas_resume(); \
    }
#define PANEL(type, function, parameters, arguments) \
    static type panel_##function parameters \
    { \
        plugin_canvas_pause(); \
        type result = function arguments; \
        plugin_canvas_resume(); \
        return result; \
    }
#else
#define ON_PANEL(function) function
#define PANEL_VOID(function, parameters, arguments)
#define PANEL(type, function, parameters, arguments)
#endif

#ifdef HAVE_LCD_PALETTE
/* What a plugin draws with the theme around it has the theme's palette too */
static void panel_viewportmanager_theme_enable(enum screen_type screen,
                                               bool enable,
                                               struct viewport *viewport)
{
    if (!core_screens)
        use_palette(!enable);
    viewportmanager_theme_enable(screen, enable, viewport);
}
static void panel_viewportmanager_theme_undo(enum screen_type screen,
                                             bool force_redraw)
{
    if (!core_screens)
        use_palette(false);     /* it may draw the theme */
    viewportmanager_theme_undo(screen, force_redraw);
    if (!core_screens && !viewportmanager_theme_enabled(screen))
        use_palette(true);
}
#else
PANEL_VOID(viewportmanager_theme_enable, (enum screen_type screen, bool
    enable, struct viewport *viewport), (screen, enable, viewport))
PANEL_VOID(viewportmanager_theme_undo, (enum screen_type screen, bool
    force_redraw), (screen, force_redraw))
#endif
PANEL_VOID(gui_synclist_init, (struct gui_synclist *lists, list_get_name
    callback_get_item_name, void *data, bool scroll_all, int selected_size,
    struct viewport *parent), (lists, callback_get_item_name, data,
    scroll_all, selected_size, parent))
PANEL_VOID(gui_synclist_set_nb_items, (struct gui_synclist *lists, int
    nb_items), (lists, nb_items))
#ifdef HAVE_PLUGIN_CANVAS
static void panel_gui_synclist_draw(struct gui_synclist *lists)
{
    plugin_canvas_list();
    gui_synclist_draw(lists);
}
#endif
PANEL_VOID(gui_synclist_select_item, (struct gui_synclist *lists, int
    item_number), (lists, item_number))
PANEL_VOID(gui_synclist_add_item, (struct gui_synclist *lists), (lists))
PANEL_VOID(gui_synclist_del_item, (struct gui_synclist *lists), (lists))
PANEL(bool, gui_synclist_do_button, (struct gui_synclist *lists, int *action),
    (lists, action))
PANEL_VOID(gui_synclist_set_title, (struct gui_synclist *lists, const
    char *title, enum themable_icons icon), (lists, title, icon))
PANEL_VOID(gui_synclist_scroll_stop, (struct gui_synclist *lists), (lists))
PANEL(enum yesno_res, gui_syncyesno_run, (const struct text_message
    *main_message, const struct text_message *yes_message, const struct
    text_message *no_message), (main_message, yes_message, no_message))
SCREEN(bool, simplelist_show_list, (struct simplelist_info *info), (info))
PANEL(bool, yesno_pop, (const char *text), (text))
PANEL(bool, yesno_pop_confirm, (const char *text), (text))
SCREEN(int, rockbox_browse, (struct browse_context *browse), (browse))
SCREEN_VOID(onplay_show_playlist_menu, (const char *path, int attr, void
    (*playlist_insert_cb)), (path, attr, playlist_insert_cb))
SCREEN_VOID(onplay_show_playlist_cat_menu, (const char *track_name, int attr,
    void (*add_to_pl_cb)), (track_name, attr, add_to_pl_cb))
SCREEN(bool, browse_id3, (struct mp3entry *id3, int playlist_display_index, int
    playlist_amount, struct tm *modified, int track_ct, int (*view_text)(const
    char *title, const char *text)), (id3, playlist_display_index,
    playlist_amount, modified, track_ct, view_text))
#ifdef HAVE_LCD_PALETTE
/* the USB screen; most events show nothing */
static long panel_default_event_handler_ex(long event,
                                           void (*callback)(void *),
                                           void *parameter)
{
    if (event != SYS_USB_CONNECTED)
        return default_event_handler_ex(event, callback, parameter);
    core_screen_begin();
    long result = default_event_handler_ex(event, callback, parameter);
    core_screen_end();
    return result;
}
static long panel_default_event_handler(long event)
{
    return panel_default_event_handler_ex(event, NULL, NULL);
}
#else
PANEL(long, default_event_handler, (long event), (event))
PANEL(long, default_event_handler_ex, (long event, void (*callback)(void *),
    void *parameter), (event, callback, parameter))
#endif
SCREEN(int, do_menu, (const struct menu_item_ex *menu, int *start_selected,
    struct viewport *parent, bool hide_theme), (menu,
    start_selected, parent, hide_theme))
SCREEN(bool, option_screen, (const struct settings_list *setting, struct
    viewport *parent, bool use_temp_var, const unsigned
    char *option_title), (setting, parent, use_temp_var, option_title))
SCREEN(bool, set_option, (const char *string, const void *variable, enum
    optiontype type, const struct opt_items *options, int numoptions, void
    (*function)(int)), (string, variable, type, options, numoptions,
    function))
SCREEN(bool, set_bool_options, (const char *string, const bool *variable, const
    char *yes_str, int yes_voice, const char *no_str, int no_voice, void
    (*function)(bool)), (string, variable, yes_str, yes_voice, no_str,
    no_voice, function))
SCREEN(bool, set_int, (const unsigned char *string, const char *unit, int
    voice_unit, const int *variable, void (*function)(int), int step, int min,
    int max, const char *(*formatter)(char *, size_t, int, const char *)),
    (string, unit, voice_unit, variable, function, step, min, max, formatter))
SCREEN(bool, set_int_ex, (const unsigned char *string, const char *unit, int
    voice_unit, const int *variable, void (*function)(int), int step, int min,
    int max, const char *(*formatter)(char *, size_t, int, const char *),
    int32_t (*get_talk_id)(int, int)), (string, unit, voice_unit, variable,
    function, step, min, max, formatter, get_talk_id))
SCREEN(bool, set_bool, (const char *string, const bool *variable), (string,
    variable))
#ifdef HAVE_LCD_COLOR
SCREEN(bool, set_color, (struct screen *display, char *title, unsigned *color,
    unsigned banned_color), (display, title, color, banned_color))
#endif
SCREEN(int, kbd_input, (char *buffer, int buflen, ucschar_t *kbd), (buffer,
    buflen, kbd))
#else
#define CORE_SCREEN(function) function
#define ON_PANEL(function) function
#endif /* HAVE_PLUGIN_CANVAS || HAVE_LCD_PALETTE */

#ifdef HAVE_PLUGIN_CANVAS
#define plugin_lcd_clear_display plugin_canvas_clear
#define plugin_lcd_update plugin_canvas_update
#define plugin_lcd_update_rect plugin_canvas_update_rect
#else
#define plugin_lcd_clear_display lcd_clear_display
#define plugin_lcd_update lcd_update
#define plugin_lcd_update_rect lcd_update_rect
#endif /* HAVE_PLUGIN_CANVAS */

#ifdef HAVE_DEVLOG
/* How often plugins put the whole screen or a part of it on the panel, for
 * the dev shell's `frames` */
unsigned long plugin_updates, plugin_part_updates;

static void counted_update(void)
{
    plugin_updates++;
    plugin_lcd_update();
}

static void counted_update_rect(int x, int y, int width, int height)
{
    plugin_part_updates++;
    plugin_lcd_update_rect(x, y, width, height);
}
#endif

#ifdef HAVE_USB_REMOTE
static const struct usb_remote_api plugin_usb_remote = {
    usb_remote_open,
    usb_remote_close,
    usb_remote_state,
    usb_remote_key,
    usb_remote_media,
    usb_remote_mouse,
};
#endif

#ifdef HAVE_MUSIC_AFTER_PLUGIN
/* A plugin runs in the codec's memory, so the music stops for it. It goes on
 * once the last one of a chain is left, unless something else was chosen. */
static struct {
    bool waits;
    int index;
    unsigned int crc;
    unsigned long elapsed, offset;
    bool on_headset, sleep_timer;
} music;

void plugin_forget_music(void)
{
    music.waits = false;
}

static bool on_headset(void)
{
#ifdef HAVE_BLUETOOTH
    return pcm_current_sink() == PCM_SINK_BT;
#else
    return false;
#endif
}

static void note_music(void)
{
    music.index = global_status.resume_index;
    music.crc = global_status.resume_crc32;
    music.elapsed = global_status.resume_elapsed;
    music.offset = global_status.resume_offset;
    music.on_headset = on_headset();
    music.sleep_timer = get_sleep_timer_active();
}

/* For plugins: the playlist starts once they are left */
static void playlist_start_after_plugin(int index, unsigned long elapsed,
                                        unsigned long offset)
{
    if (index < 0 || index >= playlist_amount())
        return;
    playlist_sync(NULL);
    global_status.resume_index = index;
    global_status.resume_crc32 = playlist_get_filename_crc32(NULL, index);
    global_status.resume_elapsed = elapsed;
    global_status.resume_offset = offset;
    note_music();
    music.waits = true;
}
#define plugin_playlist_start playlist_start_after_plugin
#else
#define plugin_playlist_start playlist_start
#endif

#ifdef HAVE_BT_REMOTE
static const struct bt_remote_api plugin_bt_remote = {
    .set_power = bluetooth_set_power, .status = bt_status,
    .disconnect = bt_disconnect, .forget = bt_forget,
    .open = bt_remote_open, .close = bt_remote_close,
    .state = bt_remote_state, .hosts = bt_remote_hosts,
    .connect = bt_remote_connect, .key = bt_remote_key,
    .media = bt_remote_media, .mouse = bt_remote_mouse,
};
#endif

static const struct plugin_api rockbox_api = {
    rbversion,
    &global_settings,
    &global_status,
#ifdef HAVE_FLASH_LANGUAGE
    &language_strings,
#else
    (unsigned char **)language_strings,
#endif
    &core_bitmaps[0],
    /* lcd */
    splashf,
    splash_progress,
    splash_progress_set_delay,
#ifdef HAVE_LCD_CONTRAST
    lcd_set_contrast,
#endif
#ifdef HAVE_DEVLOG
    counted_update,
#else
    plugin_lcd_update,
#endif
    plugin_lcd_clear_display,
    lcd_getstringsize,
    lcd_putsxy,
    lcd_putsxyf,
    lcd_puts,
    lcd_putsf,
    lcd_puts_scroll,
    lcd_scroll_stop,
    lcd_set_viewport,
    lcd_bmp_part,
#ifdef HAVE_DEVLOG
    counted_update_rect,
#else
    plugin_lcd_update_rect,
#endif
    lcd_set_drawmode,
    lcd_get_drawmode,
    screen_helper_setfont,
    lcd_drawpixel,
    lcd_drawline,
    lcd_hline,
    lcd_vline,
    lcd_drawrect,
    lcd_fillrect,
    lcd_mono_bitmap_part,
    lcd_mono_bitmap,
#if LCD_DEPTH > 1
    lcd_set_foreground,
    lcd_get_foreground,
    lcd_set_background,
    lcd_get_background,
    lcd_bitmap_part,
    lcd_bitmap,
    lcd_get_backdrop,
    lcd_set_backdrop,
#endif
#if LCD_DEPTH >= 16
    lcd_bitmap_transparent_part,
    lcd_bitmap_transparent,
#ifdef HAVE_LCD_PALETTE
    plugin_set_palette,
    lcd_set_dither,
    lcd_read_row,
#endif
#if MEMORYSIZE > 2
    lcd_blit_yuv,
#if defined(TOSHIBA_GIGABEAT_F) || defined(SANSA_E200) || defined(SANSA_C200) \
    || defined(IRIVER_H10) || defined(COWON_D2) || defined(PHILIPS_HDD1630) \
    || defined(SANSA_FUZE) || defined(SANSA_E200V2) || defined(SANSA_FUZEV2) \
    || defined(TOSHIBA_GIGABEAT_S) || defined(PHILIPS_SA9200)
    lcd_yuv_set_options,
#endif
#endif /* MEMORYSIZE > 2 */
#elif (LCD_DEPTH < 4) && (CONFIG_PLATFORM & PLATFORM_NATIVE)
    lcd_blit_mono,
    lcd_blit_grey_phase,
#endif /* LCD_DEPTH */
#if defined(HAVE_LCD_MODES) && (HAVE_LCD_MODES & LCD_MODE_PAL256)
    lcd_blit_pal256,
    lcd_pal256_update_pal,
#endif
#ifdef HAVE_LCD_INVERT
    lcd_set_invert_display,
#endif /* HAVE_LCD_INVERT */
#if defined(HAVE_LCD_MODES)
    lcd_set_mode,
#endif
#if defined(HAVE_LCD_ENABLE) || defined(HAVE_LCD_SLEEP)
    button_queue_post,
#endif
    bidi_l2v,
    is_diacritic,
    font_get_bits,
    font_load,
    font_unload,
    font_get,
    font_measurestring,
    font_getstringsize,
    font_get_width,
    screen_clear_area,
    gui_scrollbar_draw,
    get_codepage_name,

#ifdef HAVE_REMOTE_LCD
    /* remote lcd */
    lcd_remote_set_contrast,
    lcd_remote_clear_display,
    lcd_remote_puts,
    lcd_remote_puts_scroll,
    lcd_remote_scroll_stop,
    lcd_remote_set_drawmode,
    lcd_remote_get_drawmode,
    lcd_remote_setfont,
    lcd_remote_getstringsize,
    lcd_remote_drawpixel,
    lcd_remote_drawline,
    lcd_remote_hline,
    lcd_remote_vline,
    lcd_remote_drawrect,
    lcd_remote_fillrect,
    lcd_remote_mono_bitmap_part,
    lcd_remote_mono_bitmap,
    lcd_remote_putsxy,
    lcd_remote_update,
    lcd_remote_update_rect,
#if (LCD_REMOTE_DEPTH > 1)
    lcd_remote_set_foreground,
    lcd_remote_get_foreground,
    lcd_remote_set_background,
    lcd_remote_get_background,
    lcd_remote_bitmap_part,
    lcd_remote_bitmap,
#endif
#endif /* HAVE_REMOTE_LCD */
#if NB_SCREENS == 2
    {&screens[SCREEN_MAIN], &screens[SCREEN_REMOTE]},
#else
    {&screens[SCREEN_MAIN]},
#endif

    viewport_set_defaults,
    CORE_SCREEN(viewportmanager_theme_enable),
    CORE_SCREEN(viewportmanager_theme_undo),
    viewport_set_fullscreen,
    viewport_set_buffer,

#ifdef HAVE_BACKLIGHT
    /* lcd backlight */
    /* For OLED targets like the Sansa Clip, the backlight_* functions control
     * the display enable, which has essentially the same effect. */
    is_backlight_on,
    backlight_on,
    backlight_off,
    backlight_set_on_button_hold,
    backlight_set_timeout,
#ifdef HAVE_BACKLIGHT_BRIGHTNESS
    backlight_set_brightness,
#endif /* HAVE_BACKLIGHT_BRIGHTNESS */

#if CONFIG_CHARGING
    backlight_set_timeout_plugged,
#endif

#ifdef HAVE_REMOTE_LCD
    remote_backlight_on,
    remote_backlight_off,
    remote_backlight_set_timeout,
#if CONFIG_CHARGING
    remote_backlight_set_timeout_plugged,
#endif
#if defined(HAS_REMOTE_BUTTON_HOLD)
    remote_backlight_set_on_button_hold,
#endif
#endif /* HAVE_REMOTE_LCD */
#endif /* HAVE_BACKLIGHT */

    /* list */
    ON_PANEL(gui_synclist_init),
    ON_PANEL(gui_synclist_set_nb_items),
    gui_synclist_set_voice_callback,
    gui_synclist_set_icon_callback,
    gui_synclist_get_nb_items,
    gui_synclist_get_sel_pos,
    ON_PANEL(gui_synclist_draw),
    gui_synclist_speak_item,
    ON_PANEL(gui_synclist_select_item),
    ON_PANEL(gui_synclist_add_item),
    ON_PANEL(gui_synclist_del_item),
    ON_PANEL(gui_synclist_do_button),
    ON_PANEL(gui_synclist_set_title),
    ON_PANEL(gui_synclist_scroll_stop),
    ON_PANEL(gui_syncyesno_run),
    simplelist_info_init,
    CORE_SCREEN(simplelist_show_list),
    ON_PANEL(yesno_pop),
    ON_PANEL(yesno_pop_confirm),

    /* status bar */
    sb_set_title_text,
    sb_set_persistent_title,

    /* action handling */
    get_custom_action,
    get_action,
#ifdef HAVE_TOUCHSCREEN
    action_get_touchscreen_press,
    action_get_touchscreen_press_in_vp,
    action_get_touch_event,
    action_gesture_reset,
    action_gesture_get_event_in_vp,
    action_gesture_get_event,
    action_gesture_is_valid,
    action_gesture_is_pressed,
    gesture_reset,
    gesture_process,
    gesture_get_event_in_vp,
    gesture_vel_reset,
    gesture_vel_process,
    gesture_vel_get,
    gesture_flick_get_in_vp,
    gesture_flick_get,
#endif
    action_userabort,
    core_set_keyremap,

    /* button */
#if defined(HAVE_UI_TRANSITIONS) || defined(HAVE_KEYLOCK_SCREEN_OFF)
    plugin_button_get,
    plugin_button_get_w_tmo,
#else
    button_get,
    button_get_w_tmo,
#endif
    button_status,
#ifdef HAVE_BUTTON_DATA
    button_get_data,
    button_status_wdata,
#endif
    button_clear_queue,
    button_queue_count,
#ifdef HAS_BUTTON_HOLD
    button_hold,
#endif
#ifdef HAVE_SW_POWEROFF
    button_set_sw_poweroff_state,
    button_get_sw_poweroff_state,
#endif
#ifdef HAVE_TOUCHSCREEN
    touchscreen_set_mode,
    touchscreen_get_mode,
#endif

#ifdef HAVE_BUTTON_LIGHT
    buttonlight_set_timeout,
    buttonlight_off,
    buttonlight_on,
#ifdef HAVE_BUTTONLIGHT_BRIGHTNESS
    buttonlight_set_brightness,
#endif /* HAVE_BUTTONLIGHT_BRIGHTNESS */
#endif /* HAVE_BUTTON_LIGHT */

    /* file */
    open_utf8,
    PCOC_WRAPPER(open),
    PCOC_WRAPPER(creat),
    PCOC_WRAPPER(close),
    FS_PREFIX(read),
    FS_PREFIX(lseek),
    FS_PREFIX(write),
    FS_PREFIX(remove),
    FS_PREFIX(rename),
    FS_PREFIX(ftruncate),
    FS_PREFIX(ffilesize),
    fdprintf,
    read_line,
    settings_parseline,
    storage_sleep,
    STORAGE_FUNCTION(spin),
    STORAGE_FUNCTION(spindown),
#ifdef USING_STORAGE_CALLBACK
    register_storage_idle_func,
    unregister_storage_idle_func,
#endif /* USING_STORAGE_CALLBACK */
    reload_directory,
    create_numbered_filename,
    FS_PREFIX(file_exists),
    strip_extension,
    crc_32,
    crc_32r,
    filetype_get_attr,
    filetype_get_plugin,
#ifdef HAVE_DIRCACHE
    dircache_wait,
#endif

    /* dir */
    FS_PREFIX(opendir),
    FS_PREFIX(closedir),
    FS_PREFIX(readdir),
    FS_PREFIX(mkdir),
    FS_PREFIX(rmdir),
    FS_PREFIX(dir_exists),
    FS_PREFIX(dir_get_info),

    /* browsing */
    CORE_SCREEN(rockbox_browse),
    tree_get_context,
    tree_get_entries,
    tree_get_entry_at,
    set_current_file,
    set_dirfilter,
    CORE_SCREEN(onplay_show_playlist_menu),
    CORE_SCREEN(onplay_show_playlist_cat_menu),
    CORE_SCREEN(browse_id3),

    /* talking */
    talk_id,
    talk_idarray,
    talk_file,
    talk_file_or_spell,
    talk_fullpath,
    talk_dir_or_spell,
    talk_number,
    talk_value_decimal,
    talk_spell,
    talk_time,
    talk_date,
    talk_disable,
    talk_shutup,
    talk_force_shutup,
    talk_force_enqueue_next,

    /* kernel/ system */
    panicf,
#if defined(ARM_NEED_DIV0)
    __div0,
#endif
    sleep,
    yield,
    &current_tick,
    CORE_SCREEN(default_event_handler),
    CORE_SCREEN(default_event_handler_ex),
    create_thread,
    thread_self,
    thread_exit,
    thread_wait,
    thread_thaw,
#ifdef HAVE_PRIORITY_SCHEDULING
    thread_set_priority,
#endif
    mutex_init,
    mutex_lock,
    mutex_unlock,
#ifdef HAVE_SEMAPHORE_OBJECTS
    semaphore_init,
    semaphore_wait,
    semaphore_release,
#endif
    reset_poweroff_timer,
    set_sleeptimer_duration, /*stub*/
    get_sleep_timer, /*stub*/
#if (CONFIG_PLATFORM & PLATFORM_NATIVE) || defined(SONY_PSP)
#if defined(CPU_COLDFIRE)
    system_memory_guard,
#endif
    &cpu_frequency,

#ifdef HAVE_ADJUSTABLE_CPU_FREQ
#ifdef CPU_BOOST_LOGGING
    cpu_boost_,
#else
    cpu_boost,
#endif
#endif /* HAVE_ADJUSTABLE_CPU_FREQ */
#endif /* PLATFORM_NATIVE */
#ifdef HAVE_SCHEDULER_BOOSTCTRL
    trigger_cpu_boost,
    cancel_cpu_boost,
#endif

    commit_dcache,
    commit_discard_dcache,
    commit_discard_idcache,

    lc_open,
    lc_get_header,
    lc_close,

    timer_register,
    timer_unregister,
    timer_set_period,

    queue_init,
    queue_delete,
    queue_post,
    queue_wait_w_tmo,
    queue_enable_queue_send,
    queue_empty,
    queue_wait,
    queue_send,
    queue_reply,
    queue_remove_from_head,

#ifdef RB_PROFILE
    profile_thread,
    profstop,
    __cyg_profile_func_enter,
    __cyg_profile_func_exit,
#endif
    add_event,
    add_event_ex,
    remove_event,
    remove_event_ex,
    send_event,

#if (CONFIG_PLATFORM & PLATFORM_HOSTED)
    /* special simulator hooks */
#if LCD_DEPTH < 8
    sim_lcd_ex_init,
    sim_lcd_ex_update_rect,
#endif
#endif

    /* strings and memory */
    snprintf,
    vsnprintf,
    vuprintf,
    strcpy,
    strncpy,
    strlcpy,
    strlen,
    strrchr,
    strcmp,
    strncmp,
    strcasecmp,
    strncasecmp,
    strstr,
    memset,
    memcpy,
    memmove,
#if (CONFIG_PLATFORM & PLATFORM_NATIVE)
    _ctype_,
#endif
    atoi,
    strtol,
    strtoul,
    strchr,
    strcat,
    strlcat,
    memchr,
    memcmp,
    strcasestr,
    strtok_r,
    output_dyn_value,
    /* unicode stuff */
    utf8decode,
    iso_decode,
    utf16LEdecode,
    utf16BEdecode,
    utf8encode,
    utf8length,
    utf8seek,

    /* language */
    lang_is_rtl,

    /* the buflib memory management library */
    buflib_init,
    buflib_available,
    buflib_alloc,
    buflib_alloc_ex,
    buflib_alloc_maximum,
    buflib_buffer_in,
    buflib_buffer_out,
    buflib_free,
    buflib_shrink,
    buflib_get_data,

    /* sound */
    adjust_volume,
    sound_set,
    sound_current, /*stub*/
    sound_default,
    sound_min,
    sound_max,
    sound_unit,
    sound_val2phys,
#ifdef AUDIOHW_HAVE_EQ
    sound_enum_hw_eq_band_setting,
#endif
#if defined (HAVE_PITCHCONTROL)
    sound_get_pitch,
    sound_set_pitch,
#endif
    pcm_play_lock,
    pcm_play_unlock,
    pcm_current_sink_caps,
    beep_play,
#ifdef HAVE_RECORDING
    &rec_freq_sampr[0],
    pcm_init_recording,
    pcm_close_recording,
    pcm_record_data,
    pcm_stop_recording,
    pcm_calculate_rec_peaks,
    audio_set_recording_gain,
#endif /* HAVE_RECORDING */
#if INPUT_SRC_CAPS != 0
    audio_set_output_source,
    audio_set_input_source,
#endif
    dsp_set_crossfeed_type ,
    dsp_eq_enable,
    dsp_dither_enable,
#ifdef HAVE_PITCHCONTROL
    dsp_get_timestretch,
    dsp_set_timestretch,
    dsp_timestretch_enable,
    dsp_timestretch_available,
#endif
    dsp_configure,
    dsp_get_config,
    dsp_process,

    mixer_channel_status,
    mixer_channel_get_buffer,
    mixer_channel_calculate_peaks,
    mixer_channel_play_data,
    mixer_channel_play_pause,
    mixer_channel_stop,
    mixer_channel_set_amplitude,
    mixer_channel_get_bytes_waiting,
    mixer_channel_set_buffer_hook,
    mixer_set_frequency,
    mixer_get_frequency,

    pcmbuf_fade,
    pcmbuf_set_low_latency,
    system_sound_play,
    keyclick_click,

    /* metadata */
    get_metadata,
    get_codec_string,
    count_mp3_frames,
    create_xing_header,
#ifdef HAVE_TAGCACHE
    tagtree_entries_iterate,
    tagcache_search,
    tagcache_search_set_uniqbuf,
    tagcache_search_add_filter,
    tagcache_get_next,
    tagcache_retrieve,
    tagcache_search_finish,
    tagcache_get_numeric,
    tagcache_get_stat,
    tagcache_commit_finalize,
#if defined(HAVE_TC_RAMCACHE)
    tagcache_is_in_ram,
#if defined(HAVE_DIRCACHE)
    tagcache_fill_tags,
#endif /* HAVE_DIRCACHE */
#endif /* HAVE_TC_RAMCACHE */
#endif /* HAVE_TAGCACHE */

#ifdef HAVE_ALBUMART
    search_albumart_files,
#endif

    /* playback control */
    playlist_get_current,
    playlist_get_resume_info,
    playlist_get_track_info,
    playlist_get_first_index,
    playlist_get_display_index,
    playlist_entries_iterate,
    playlist_amount,
    playlist_resume,
    playlist_resume_track,
    playlist_set_modified,
    plugin_playlist_start,
    playlist_sync,
    playlist_remove_all_tracks,
    playlist_create,
    playlist_insert_track,
    playlist_insert_directory,
    playlist_insert_playlist,
    playlist_insert_context_create,
    playlist_insert_context_release,
    playlist_shuffle,
    warn_on_pl_erase,
    audio_play,
    audio_stop,
    audio_pause,
    audio_resume,
    audio_next,
    audio_prev,
    audio_pre_ff_rewind,
    audio_ff_rewind,
    audio_next_track,
    audio_status,
    audio_current_track,
    audio_flush_and_reload_tracks,
    audio_get_file_pos,
    add_playbacklog,

    /* menu */
    root_menu_get_options,
    CORE_SCREEN(do_menu),
    root_menu_set_default,
    root_menu_write_to_cfg,
    root_menu_load_from_cfg,

    /* options */
    get_settings_list,
    find_setting,
    settings_save,
    CORE_SCREEN(option_screen),
    CORE_SCREEN(set_option),
    CORE_SCREEN(set_bool_options),
    CORE_SCREEN(set_int),
    CORE_SCREEN(set_int_ex),
    CORE_SCREEN(set_bool),
#ifdef HAVE_LCD_COLOR
    CORE_SCREEN(set_color),
#endif

    /* power */
    &device_battery_tables,
    battery_level,
    battery_level_safe,
    battery_time,
    battery_voltage,
    battery_current,
#if CONFIG_CHARGING
    charger_inserted,
# if CONFIG_CHARGING >= CHARGING_MONITOR
    charging_state,
# endif
#endif

    /* usb */
    usb_inserted,
    usb_acknowledge,
#ifdef USB_ENABLE_HID
    usb_hid_send,
#endif
#ifdef USB_ENABLE_AUDIO
    usb_audio_get_playing,
#endif

    /* misc */
#if (CONFIG_PLATFORM & PLATFORM_NATIVE)
    __errno,
#endif
    led,
    srand,
    rand,
    (void *)qsort,
    CORE_SCREEN(kbd_input),
    get_time,
    gmtime_r,
#if CONFIG_RTC
    mktime,
#endif
    format_time_auto,
#if defined(DEBUG) || defined(SIMULATOR)
    debugf,
#endif
#ifdef ROCKBOX_HAS_LOGF
    _logf,
#endif
#ifdef HAVE_DEVLOG
    dev_msg,
#endif
    codec_thread_do_callback,
    codec_load_file,
    codec_run_proc,
    codec_close,
    get_codec_filename,
    find_array_ptr,
    remove_array_ptr,
    round_value_to_list32,

    read_bmp_file,
    read_bmp_fd,
#ifdef HAVE_JPEG
    read_jpeg_file,
    read_jpeg_fd,
#endif
    screen_dump_set_hook,

#ifdef HAVE_WHEEL_POSITION
    wheel_status,
    wheel_send_events,
#endif

#if !defined(SIMULATOR) && (defined(IRIVER_H100_SERIES) || defined(IRIVER_H300_SERIES))
    /* Routines for the iriver_flash -plugin. */
    detect_original_firmware,
    detect_flashed_ramimage,
    detect_flashed_romimage,
#endif

    /*plugin*/
    plugin_open,
    plugin_get_buffer,
    plugin_get_audio_buffer,     /* defined in plugin.c */
    plugin_release_audio_buffer, /* defined in plugin.c */
    plugin_tsr,                  /* defined in plugin.c */
    plugin_get_current_filename,
    plugin_reserve_buffer,

    /* reboot and poweroff */
    sys_poweroff,
    sys_reboot,

    /* pathfuncs */
    fix_path_part,
#ifdef HAVE_MULTIVOLUME
    path_strip_volume,
#endif

#ifdef HAVE_HW_H264
    &target_hw_h264_api,
#endif
#ifdef HAVE_JPEG
    clip_jpeg_fd,
#endif

    /* new stuff at the end, sort into place next time
       the API gets incompatible */
    settings_apply,
#ifdef HAVE_BLUETOOTH
    pcm_sink_latency_ms,
#endif
#ifdef HAVE_TOUCH_GESTURES
    transition_edge_zone,
    transition_back_zone,
    transition_swipe_taken,
    transition_arrived_moving,
#endif
#ifdef HAVE_KEY_TEXT
    key_text,
#endif
#if defined(HAVE_MODERN_PLUGINS) && CONFIG_RTC
    set_time,
#endif
#ifdef HAVE_ONSCREEN_PAD
    onscreen_pad_enable,
    onscreen_pad_layout,
    onscreen_pad_hit,
    onscreen_pad_held,
#endif
#ifdef HAVE_MODERN_PLUGINS
    plugin_card_space,
#ifdef HAVE_LCD_ENABLE
    lcd_active,
#endif
#endif
#ifdef YP3_SL6801
    yp3_board,
#endif
#if defined(HAVE_ALBUMART_CACHE) && defined(HAVE_SMALL_PICTURES)
    jpeg_row_code_size,
#endif
#if defined(HAVE_ALBUMART_CACHE) && defined(HAVE_MODERN_PLUGINS)
    albumart_cache_make,
    albumart_cache_stop,
#endif
#ifdef HAVE_ACCELEROMETER
    accelerometer_read,
#endif
#ifdef HAVE_PLAYER_LINK
    &player_link,
#endif
#ifdef HAVE_USB_REMOTE
    &plugin_usb_remote,
#endif
#ifdef TOUCHSCREEN_POINTS
    touchscreen_read_points,
#endif
#ifdef HAVE_BT_REMOTE
    &plugin_bt_remote,
#endif
#ifdef HAVE_KEYLOCK_SCREEN_OFF
    plugin_keeps_running_locked,
    plugin_is_locked,
    plugin_locked_ticks,
#endif
#ifdef HAVE_PLUGIN_VSCROLL
    lcd_vscroll,
#ifdef HAVE_LCD_VSCROLL_SWITCH
    &lcd_vscroll_way,
#endif
#endif
#ifdef HAVE_GAMEPAD_GAMES
    bt_hid_connected,
#endif
};

static int plugin_buffer_handle;

#if defined(HAVE_FONT_FALLBACK) && !defined(FONT_FALLBACK_KEEP)
static void free_audio_buffer(void)
{
    plugin_buffer_handle = core_free(plugin_buffer_handle);
    font_fallback_let_go();
}
#else
#define free_audio_buffer() (plugin_buffer_handle = core_free(plugin_buffer_handle))
#endif

#ifdef HAVE_DEVLOG
static int plugin_running;            /* plugin_is_running() */
#endif
static size_t plugin_buffer_size;

#ifdef HAVE_USB_AFTER_PLUGIN
/* The disk's buffers come from the heap, all of which this plugin may hold.
 * So it is told of USB and leaves, and only then is USB answered. If it was
 * in a menu or question of the core's, it may not look at what that returned:
 * the event comes twice more, for its own loop, with 1 and 2 as its data
 * (usb.c's numbers are negative). If it stays all the same, the user is asked
 * to leave it. */
bool plugin_lets_usb_in(intptr_t *seqnum)
{
    if (*seqnum >= 0 && !usb_unacknowledged())
        return false;           /* the plugin left at the first */
    if (!current_plugin_handle || pfn_tsr_exit || plugin_buffer_handle <= 0)
    {
        if (*seqnum >= 0)
            *seqnum = usb_unacknowledged();
        return true;
    }
    list_forget_current();
    if (*seqnum == 2)
        splash(HZ*2, ID2P(LANG_QUIT_FOR_USB));
    else
        button_queue_post(SYS_USB_CONNECTED, *seqnum == 1 ? 2 : 1);
    return false;
}

/* The plugin has left. true: USB had waited for that */
static bool let_usb_in(void)
{
    intptr_t seqnum = usb_unacknowledged();

    if (seqnum)
        answer_usb(seqnum);
    return seqnum != 0;
}
#endif

#ifdef HAVE_GAME_KEYS
static bool is_game(const char *plugin)
{
    return !strncmp(plugin, PLUGIN_GAMES_DIR "/", sizeof(PLUGIN_GAMES_DIR)) ||
           !strncmp(plugin, PLUGIN_DEMOS_DIR "/", sizeof(PLUGIN_DEMOS_DIR));
}
#endif

#ifdef HAVE_MUSIC_AFTER_PLUGIN
static void stop_music(void)
{
    int status = audio_status();

    audio_hard_stop();      /* saves the position */
    if (!status)
        return;             /* a note of the chain's first plugin stays */
    note_music();
    music.waits = status == AUDIO_STATUS_PLAY &&    /* not paused */
                  global_status.resume_index != -1;
}

/* Not out of the speaker after a headset has gone, nor after the sleep timer */
static bool may_still_play(void)
{
    return (!music.on_headset || on_headset()) &&
           (!music.sleep_timer || get_sleep_timer_active());
}

static void go_on_with_music(int plugin_result)
{
    if (!music.waits || current_plugin_handle /* resident, or runs on */ ||
        plugin_result == PLUGIN_GOTO_PLUGIN)
        return;
    music.waits = false;
    if (plugin_result != PLUGIN_USB_CONNECTED &&
        plugin_result != PLUGIN_POWEROFF && !audio_status() &&
        may_still_play() &&
        global_status.resume_index == music.index &&
        (unsigned int)global_status.resume_crc32 == music.crc &&
        (unsigned long)global_status.resume_elapsed == music.elapsed &&
        (unsigned long)global_status.resume_offset == music.offset &&
        music.index < playlist_amount() &&
        playlist_get_filename_crc32(NULL, music.index) == music.crc)
        playlist_start(music.index, music.elapsed, music.offset);
}

static int load_and_run(const char* plugin, const void* parameter)
#else
int plugin_load(const char* plugin, const void* parameter)
#endif
{
    struct plugin_header *p_hdr;
    struct lc_header     *hdr;
    const char * resume_plugin = NULL;

    if (!plugin)
        return PLUGIN_ERROR;

    /* for some plugins, the SBS can be left enabled */
    const char *sepch = strrchr(plugin, PATH_SEPCH);
    bool theme_enabled = sepch && (!strcmp("properties.rock", sepch + 1) ||
                                   !strcmp("playing_time.rock", sepch + 1) ||
                                   !strcmp("main_menu_config.rock", sepch + 1) ||
                                   !strcmp("text_viewer.rock", sepch + 1) ||
                                   !strcmp("view_text.rock", sepch + 1) ||
                                   !strcmp("disktidy.rock", sepch + 1) ||
                                   !strcmp("open_plugins.rock", sepch + 1));

    if (current_plugin_handle)
    {
        if (!pfn_tsr_exit)
        {
            /* not allowing another plugin to load */
            logf("Attempt to load plugin `%s` while another non-TSR plugin `%s` is running.", plugin, current_plugin);
            return PLUGIN_OK;
        }

        /* if we have a resident old plugin and a callback */
        bool reenter = (strcmp(current_plugin, plugin) == 0);
#ifdef HAVE_PLUGIN_CANVAS
        /* it may ask something first, clear of the round corners */
        p_hdr = lc_get_header(current_plugin_handle);
        if (!p_hdr->full_panel)
            plugin_canvas_begin();
        screen_helper_setfont(FONT_UI);
#endif
        int exit_status = pfn_tsr_exit(reenter);
#ifdef HAVE_PLUGIN_CANVAS
        plugin_canvas_end();
        lcd_clear_display();    /* menus leave the rows between their parts */
#endif
        if (exit_status == PLUGIN_TSR_CONTINUE)
        {
            /* not allowing another plugin to load */
            return PLUGIN_OK;
        }
        else
        {
            lc_close(current_plugin_handle);
            current_plugin_handle = pfn_tsr_exit = NULL;
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
            module_arena_release_plugin();
#endif
            free_audio_buffer();

            if (!reenter)
                resume_plugin = strdupa(current_plugin);
            else if (exit_status == PLUGIN_TSR_TERMINATE)
                return PLUGIN_OK; /* don't even load the new plugin either */
        }
    }

#ifdef HAVE_DISK_STORAGE
    if (!storage_disk_is_active())
        splash(0, ID2P(LANG_WAIT));
#endif
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
    /* Claim intent before stopping: queued playback cannot reload an overlay
     * while stop/unload complete. Every loader is guarded in codecs.c. */
#ifdef HAVE_RECORDING
    /* not over the recording engine's encoder (see skin_data_load()) */
    if (audio_recording_ready())
    {
        dev_msg("plugin", "%s: not loaded over the recording engine", plugin);
        return PLUGIN_ERROR;
    }
#endif
    if (!module_arena_request_plugin())
    {
        dev_msg("plugin", "%s: module arena request refused", plugin);
        return PLUGIN_ERROR;
    }
#ifdef HAVE_MUSIC_AFTER_PLUGIN
    stop_music();
#else
    audio_hard_stop();
#endif
    codec_unload();
    if (!module_arena_acquire_plugin())
    {
        dev_msg("plugin", "%s: module arena not acquired", plugin);
        module_arena_release_plugin();
        return PLUGIN_ERROR;
    }
#endif
    strcpy(current_plugin, plugin);
    current_plugin_handle = lc_open(plugin, pluginbuf, PLUGIN_BUFFER_SIZE);
    if (current_plugin_handle == NULL) {
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
        module_arena_release_plugin();
#endif
        if (global_settings.talk_menu)
        {
            talk_id(LANG_PLUGIN_CANT_OPEN, false);
            talk_spell(plugin, true);
            talk_force_enqueue_next();
        }
        /* (voiced above) */
        splashf(HZ*2, str(LANG_PLUGIN_CANT_OPEN), plugin);
        return -1;
    }

    p_hdr = lc_get_header(current_plugin_handle);
    hdr = p_hdr ? &p_hdr->lc_hdr : NULL;

    if (hdr == NULL
        || hdr->magic != PLUGIN_MAGIC
        || hdr->target_id != TARGET_ID
#if (CONFIG_PLATFORM & PLATFORM_NATIVE)
        || hdr->load_addr != pluginbuf
        || hdr->end_addr > pluginbuf + PLUGIN_BUFFER_SIZE
#endif
        )
    {
        hdr = NULL;
    }

    if (hdr == NULL || hdr->api_version != PLUGIN_API_VERSION ||
#ifdef HAVE_EXACT_MODULE_API
        hdr->build_id != MODULE_BUILD_ID ||
        p_hdr->api_size != sizeof(struct plugin_api))
#else
        p_hdr->api_size > sizeof(struct plugin_api))
#endif
    {
        lc_close(current_plugin_handle);
        current_plugin_handle = NULL;
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
        module_arena_release_plugin();
#endif
        splash(HZ*2, hdr ? ID2P(LANG_PLUGIN_WRONG_VERSION)
                         : ID2P(LANG_PLUGIN_WRONG_MODEL));
        return -1;
    }

#if (CONFIG_PLATFORM & PLATFORM_NATIVE)
    /* tlsf crashes observed on arm with 0x4 aligned addresses */
    plugin_size = ALIGN_UP(hdr->end_addr - pluginbuf, 0x8);
#else
    plugin_size = 0;
#endif

    *(p_hdr->api) = &rockbox_api;
    lcd_set_viewport(NULL);
#ifdef HAVE_LCD_PALETTE
    core_screens = 0;           /* a plugin can leave from a menu's callback */
    lcd_save_palette(plugin_palette);
    if (!theme_enabled)
        set_default_plugin_palette();
#endif
    if (!theme_enabled)
        lcd_clear_display();

#ifdef HAVE_REMOTE_LCD
    lcd_remote_set_viewport(NULL);
    lcd_remote_clear_display();
    lcd_remote_update();
#endif
    if (get_current_activity() == ACTIVITY_WPS)
        push_activity_without_refresh(ACTIVITY_PLUGIN);
    else
        push_current_activity(ACTIVITY_PLUGIN);
#ifdef HAVE_ALBUMART_CACHE
    /* no cover's decode takes heap from here on */
    albumart_cache_release();
#endif
    /* some plugins assume the entry cache doesn't move and save pointers to it
     * they should be fixed properly instead of this lock */
    struct tree_context *tc = tree_get_context();
    tree_lock_cache(tc);
    int *last_dirfilter_p = tc->dirfilter; /* store incoming dirfilter pointer */

    if (!theme_enabled)
        FOR_NB_SCREENS(i)
            viewportmanager_theme_enable(i, false, NULL);

#ifdef HAVE_TOUCHSCREEN
    touchscreen_set_mode(TOUCHSCREEN_BUTTON);
#endif

    /* allow voice to back off if the plugin needs lots of memory */
    if (!global_settings.talk_menu)
        talk_buffer_set_policy(TALK_BUFFER_LOOSE);

#ifdef HAVE_PLUGIN_CANVAS
    if (!p_hdr->full_panel)
        plugin_canvas_begin();
#endif
    screen_helper_setfont(FONT_UI);

    plugin_check_open_close__enter();

/* the YP3 pad's simulator keeps it too (buttonmap/yp3.c) */
#if defined(HAVE_SELECT_POWER_KEY) && \
    (!defined(SIMULATOR) || CONFIG_KEYPAD == YP3_PAD)
    /* games hold Select: no power-off hold while a plugin runs */
    button_set_power_hold(false);
#endif
#ifdef HAVE_GAME_KEYS
    button_set_game_keys(!p_hdr->own_keys && is_game(plugin));
#endif
#ifdef HAVE_DEVLOG
    plugin_running++;
#endif
#ifdef HAVE_KEYLOCK_SCREEN_OFF
    plugin_lock_begin(plugin);
#endif
    int rc = p_hdr->entry_point(parameter); /* run the loaded plugin */
#ifdef HAVE_KEYLOCK_SCREEN_OFF
    plugin_lock_end();
#endif
#ifdef HAVE_DEVLOG
    plugin_running--;
#endif
#ifdef HAVE_GAME_KEYS
    button_set_game_keys(false);
#endif
#ifdef HAVE_PLAYER_LINK
    player_link.close();
#endif
#ifdef HAVE_USB_REMOTE
    usb_remote_close();
#endif
#ifdef HAVE_BT_REMOTE
    bt_remote_close();
#endif
#if defined(HAVE_SELECT_POWER_KEY) && \
    (!defined(SIMULATOR) || CONFIG_KEYPAD == YP3_PAD)
    button_set_power_hold(true);
#endif

#ifdef HAVE_PLUGIN_CANVAS
    plugin_canvas_end();
#endif

    /* unlock the tree and restore the dirfilter pointer */
    tree_unlock_cache(tc);
    tc->dirfilter = last_dirfilter_p;

    pop_current_activity_without_refresh();
    if (get_current_activity() != ACTIVITY_WPS)
    {
        FOR_NB_SCREENS(i)
            skin_update(CUSTOM_STATUSBAR, i, SKIN_REFRESH_ALL);
        sb_skin_force_next_update();
    }

    if (!pfn_tsr_exit)
    {   /* close handle if plugin is no tsr one */
        lc_close(current_plugin_handle);
        current_plugin_handle = NULL;
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
        module_arena_release_plugin();
#endif
        free_audio_buffer();
    }

    talk_buffer_set_policy(TALK_BUFFER_DEFAULT);

    /* Go back to the global setting in case the plugin changed it */
#ifdef HAVE_TOUCHSCREEN
    touchscreen_set_mode(global_settings.touch_mode);
#endif
    /* restore default vp */
#ifdef HAVE_LCD_PALETTE
    lcd_set_dither(false);
    use_palette(false);
#endif
    lcd_set_viewport(NULL);
    screen_helper_setfont(FONT_UI);
#if LCD_DEPTH > 1
#ifdef HAVE_LCD_COLOR
    lcd_set_drawinfo(DRMODE_SOLID, global_settings.fg_color,
                                   global_settings.bg_color);
#else
    lcd_set_drawinfo(DRMODE_SOLID, LCD_DEFAULT_FG, LCD_DEFAULT_BG);
#endif
#else /* LCD_DEPTH == 1 */
    lcd_set_drawmode(DRMODE_SOLID);
#endif /* LCD_DEPTH */

#ifdef HAVE_REMOTE_LCD
    lcd_remote_set_viewport(NULL);

#if LCD_REMOTE_DEPTH > 1
    lcd_remote_set_drawinfo(DRMODE_SOLID, LCD_REMOTE_DEFAULT_FG,
                            LCD_REMOTE_DEFAULT_BG);
#else
    lcd_remote_set_drawmode(DRMODE_SOLID);
#endif
#endif

#ifdef HAVE_REMOTE_LCD
    lcd_remote_clear_display();
#endif

    if (!theme_enabled)
    {
        lcd_clear_display();
        FOR_NB_SCREENS(i)
            viewportmanager_theme_undo(i, true);
    }
    else
        /* fix dangling sbs_title pointer */
        FOR_NB_SCREENS(i)
            sb_set_title_text(NULL, Icon_NOICON, i);

    plugin_check_open_close__exit();

    status_save(false);

    /* Reseed the RNG as plugins may have mucked with it */
    srand(prng_newseed());

    if (rc == PLUGIN_ERROR)
    {
        dev_msg("plugin", "%s returned error", plugin);
        splash(HZ*2, ID2P(LANG_PLUGIN_ERROR));
    }

#ifdef HAVE_USB_AFTER_PLUGIN
    if (let_usb_in())
        rc = PLUGIN_USB_CONNECTED;
#endif

    if (resume_plugin && rc != PLUGIN_GOTO_PLUGIN && !pfn_tsr_exit)
    {
            /*plugin = resume_plugin;*/
            /*parameter = rockbox_api.plugin_tsr;*/
            return plugin_load(resume_plugin, rockbox_api.plugin_tsr);
    }
    return rc;
}

#ifdef HAVE_MUSIC_AFTER_PLUGIN
int plugin_load(const char* plugin, const void* parameter)
{
    int rc = load_and_run(plugin, parameter);

    go_on_with_music(rc);
    return rc;
}
#endif

/* For Terminate Stay Resident plugins
 * Locks buffer_size bytes of the plugin buffer
 * freed on plugin exit; call plugin_get_buffer first then reserve all
 * or a portion with plugin_reserve_buffer()
 * Returns size of buffer remaining */
size_t plugin_reserve_buffer(size_t buffer_size)
{
    size_t locked_size = 0;

    if (current_plugin_handle)
    {
        locked_size = ALIGN_UP(plugin_size + buffer_size, 0x8);
        if (locked_size > PLUGIN_BUFFER_SIZE)
            locked_size = PLUGIN_BUFFER_SIZE;

        plugin_size = locked_size;
    }

    return (PLUGIN_BUFFER_SIZE - locked_size);
}

/* Returns a pointer to the portion of the plugin buffer that is not already
   being used.  If no plugin is loaded, returns the entire plugin buffer */
void* plugin_get_buffer(size_t *buffer_size)
{
    int buffer_pos;

    if (current_plugin_handle)
    {
        if (plugin_size >= PLUGIN_BUFFER_SIZE)
            return NULL;

        *buffer_size = PLUGIN_BUFFER_SIZE-plugin_size;
        buffer_pos = plugin_size;
    }
    else
    {
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
        /* The plugin buffer is also the codec's arena: core users (tagtree's
         * random fill, bookmarks, the playlist viewer...) wrote over the
         * running codec (HardFaults with pc in the codec). */
        if (module_arena_codec_active())
        {
            dev_log("plugin_get_buffer: refused, codec loaded (caller %p)",
                        __builtin_return_address(0));
            *buffer_size = 0;
            return NULL;
        }
#endif
        *buffer_size = PLUGIN_BUFFER_SIZE;
        buffer_pos = 0;
    }

    return &pluginbuf[buffer_pos];
}

#if defined(HAVE_FONT_FALLBACK) && !defined(FONT_FALLBACK_KEEP)
/* Does the font lack a letter of the player's language? */
static bool language_needs_fallback(void)
{
    for (int id = 0; id < LANG_LAST_INDEX_IN_ARRAY; id++)
        if (font_needs_fallback(str(id), FONT_UI))
            return true;
    return false;
}
#endif

/* Returns a pointer to the mp3 buffer.
   Playback gets stopped, to avoid conflicts.
   Talk buffer is stolen as well.
 */
static void* plugin_get_audio_buffer(size_t *buffer_size)
{
    if (plugin_buffer_handle <= 0)
    {
#ifdef HAVE_SKIN_UNLOAD
        skin_unload_visited();
#endif
#if defined(HAVE_FONT_FALLBACK) && !defined(FONT_FALLBACK_KEEP)
        /* loaded: a name on the card was just shown with it, perhaps in the
         * list that the plugin was opened from */
        bool foreign = font_fallback_loaded() || language_needs_fallback();
#endif
        plugin_buffer_handle = core_alloc_maximum(&plugin_buffer_size,
                                                  &buflib_ops_locked);
#if defined(HAVE_FONT_FALLBACK) && !defined(FONT_FALLBACK_KEEP)
        if (foreign)
        {
            /* the music has given its memory up now: room for the fallback
             * font, or the plugin's texts would be boxes */
            plugin_buffer_handle = core_free(plugin_buffer_handle);
            font_fallback_hold();
            plugin_buffer_handle = core_alloc_maximum(&plugin_buffer_size,
                                                      &buflib_ops_locked);
        }
#endif
#if defined(SL6801_FAMILY)
        /* a failed handle's data pointer is garbage (it was the plugin's
         * own load address) */
        if (plugin_buffer_handle <= 0)
        {
            plugin_buffer_handle = 0;
            plugin_buffer_size = 0;
            if (buffer_size)
                *buffer_size = 0;
            return NULL;
        }
#endif
    }

    if (buffer_size)
        *buffer_size = plugin_buffer_size;

    return core_get_data(plugin_buffer_handle);
}

static void plugin_release_audio_buffer(void)
{
    if (plugin_buffer_handle > 0)
    {
        free_audio_buffer();
        plugin_buffer_size = 0;
    }
}

/* The plugin wants to stay resident after leaving its main function, e.g.
   runs from timer or own thread. The callback is registered to later
   instruct it to free its resources before a new plugin gets loaded. */
static void plugin_tsr(int (*exit_callback)(bool))
{
    pfn_tsr_exit = exit_callback; /* remember the callback for later */
}

int plugin_open(const char *plugin, const char *parameter)
{
    open_plugin_add_path(ID2P(LANG_OPEN_PLUGIN), plugin, parameter);
    return PLUGIN_GOTO_PLUGIN;
}

char *plugin_get_current_filename(void)
{
    return current_plugin;
}

#ifdef HAVE_DEVLOG
/* A plugin's code is running, whatever screen it shows: one in its own
 * settings (set_option) has another activity (YP3 gate torture 123: Sudoku
 * in an option list read as no plugin, and the next play's codecs were
 * refused the arena) */
bool plugin_is_running(void)
{
    return plugin_running > 0;
}

/* A plugin took the audio buffer (core_alloc_maximum(): the heap is gone)
 * and stopped playback for its run: the UI's own ways to play are closed
 * meanwhile (imageviewer's menu), and a play then panicked in
 * audio_reset_buffer() with no heap for its buffer */
bool plugin_holds_audio_buffer(void)
{
    return plugin_buffer_handle > 0;
}
#endif
