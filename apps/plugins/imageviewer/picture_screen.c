/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The picture, and what lies over it: a caption for a moment, and on touch
 * players the controls after a tap. */
#include "folder.h"
#include "picture.h"
#include "viewer_screens.h"
#include "viewer_settings.h"

enum { ID_PREVIOUS = 1, ID_NEXT, ID_ZOOM_IN, ID_ZOOM_OUT, ID_SLIDESHOW, ID_STOP_MUSIC };

#define CAPTION_TIME     (2 * HZ)
#define DOUBLE_TAP_TIME  (HZ * 4 / 10)
#define PAN_SHARE        5
#define BAND_OPACITY     215

static struct
{
    bool is_alone;                      /* a cover, or for another plugin */
    bool controls;
    bool caption;
    bool slideshow;
    int skipped;                        /* slides in a row */
    long caption_end, next_slide, next_frame;
    long last_tap;
    int touch_x, touch_y;               /* while a picture is dragged */
    int progress;                       /* thousandths */
    long next_bar;                      /* when it is drawn again */
} view;

static struct rect whole_screen(void)
{
    return (struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT };
}

static bool is_due(long tick)
{
    return !TIME_BEFORE(*rb->current_tick, tick);
}

/* ---- Areas ------------------------------------------------------------------------ */

/* Bands go from edge to edge; their contents keep to ui_screen_area(). */
static struct rect top_band(void)
{
    struct rect screen = whole_screen();
    return rect_cut_top(&screen, ui_metrics.header);
}

static struct rect bottom_band(int content_height)
{
    struct rect screen = whole_screen(), area = ui_screen_area();
    int below = LCD_HEIGHT - rect_bottom(area);
    return rect_cut_bottom(&screen, content_height + 2 * ui_metrics.gap + below);
}

static struct rect band_content(struct rect band)
{
    struct rect content = rect_intersection(band, ui_screen_area());
    return rect_inset(content, 0, ui_metrics.gap);
}

static struct rect controls_band(void) { return bottom_band(ui_metrics.button); }
static struct rect caption_band(void) { return bottom_band(2 * ui_metrics.text); }
static struct rect progress_band(void) { return bottom_band(UI_SMALL ? 2 : 4); }

/* ---- What to do next ---------------------------------------------------------------- */

/* Ticks a second for what is going on now; a still picture needs none. */
static void set_pace(void)
{
    int rate = 0, frame_delay = picture_frame_delay();

    if (picture_state() == PICTURE_WORKING)
        rate = 10;
    else if (frame_delay)
        rate = MAX(HZ / frame_delay, 5);
    else if (view.caption || view.slideshow)
        rate = 5;
    ui_set_tick_rate(rate);
}

/* The picture before stays on the display until the next one is there. */
static void show_work(void)
{
    view.progress = 0;
    ui_redraw_rect(progress_band());
    set_pace();
}

static void open_current(void)
{
    picture_open(folder_path());
    set_pace();
}

static bool has_others(void)
{
    return !view.is_alone && folder_count() > 1;
}

static bool go_to_other(int direction)
{
    bool picture_shown = picture_state() == PICTURE_READY || view.slideshow;

    if (!has_others() || !folder_move(direction))
        return false;
    open_current();
    show_work();
    if (!picture_shown)
        ui_redraw();                    /* the name, or why there is none */
    return true;
}

static void set_zoom(int level, int x, int y)
{
    if (level == picture_zoom() || level < 0 || level >= picture_zoom_levels())
        return;
    picture_set_zoom(level, x, y);
    view.slideshow = false;
    show_work();
}

static void set_zoom_in_middle(int level)
{
    if (level >= picture_zoom_levels())
        ui_toast(ui_tr(IMAGEVIEWER_FULL_SIZE));
    set_zoom(level, LCD_WIDTH / 2, LCD_HEIGHT / 2);
}

static void start_slide(void)
{
    view.next_slide = *rb->current_tick + viewer_settings.slideshow_seconds * HZ;
}

static void toggle_slideshow(void)
{
    view.slideshow = !view.slideshow;
    view.controls = false;
    view.skipped = 0;
    start_slide();
    ui_toast(ui_tr(view.slideshow ? IMAGEVIEWER_SLIDESHOW : IMAGEVIEWER_SLIDESHOW_STOPPED));
    set_pace();
    ui_redraw();
}

/* ---- Drawing -------------------------------------------------------------------------- */

static void draw_band(struct rect band)
{
    ui_fill_alpha(band, ui_colors.background, BAND_OPACITY);
}

static void draw_caption(void)
{
    char number[8], count[8], facts[32];
    struct rect content = band_content(caption_band());

    draw_band(caption_band());
    ui_text(rect_cut_top(&content, ui_metrics.text), folder_name(), ui_colors.text, UI_CENTER);
    if (folder_count() < 2)
        return;
    rb->snprintf(number, sizeof(number), "%d", folder_number());
    rb->snprintf(count, sizeof(count), "%d", folder_count());
    ui_format(facts, sizeof(facts), ui_tr(IMAGEVIEWER_PLACE), number, count);
    ui_text(content, facts, ui_colors.text_dim, UI_CENTER);
}

struct control { enum ui_icon icon; int id; };

static void draw_controls(void)
{
    static const struct control in_folder[] = {
        { UI_ICON_PREVIOUS, ID_PREVIOUS }, { UI_ICON_MINUS, ID_ZOOM_OUT },
        { UI_ICON_PLAY, ID_SLIDESHOW }, { UI_ICON_PLUS, ID_ZOOM_IN },
        { UI_ICON_NEXT, ID_NEXT } };
    static const struct control alone[] = {
        { UI_ICON_MINUS, ID_ZOOM_OUT }, { UI_ICON_PLUS, ID_ZOOM_IN } };
    const struct control *buttons = has_others() ? in_folder : alone;
    int count = has_others() ? ARRAYLEN(in_folder) : ARRAYLEN(alone);
    struct rect header = rect_intersection(whole_screen(), ui_screen_area());
    struct rect content = band_content(controls_band());

    draw_band(top_band());
    ui_header(&header, folder_name(), true);
    draw_band(controls_band());
    bool mirrored = ui_mirror_pause();  /* next is at the right, as on a player */
    for (int i = 0; i < count; i++)
        ui_icon_button(rect_column(content, i, count, ui_metrics.gap),
                       buttons[i].icon, UI_SECONDARY, buttons[i].id);
    ui_mirror_resume(mirrored);
}

static void draw_hint(void)
{
    const char *text = ui_tr(view.is_alone ? IMAGEVIEWER_HINT_ALONE
                             : UI_TOUCH || picture_zoom_levels() > 1 ? IMAGEVIEWER_HINT_FOLDER
                             : IMAGEVIEWER_HINT_SMALL_PICTURE);
    int margin = ui_metrics.margin;
    struct rect area = ui_screen_area();
    int height = ui_text_wrapped_height(area.w - 2 * margin, text) + 2 * margin;

    rect_cut_bottom(&area, margin);
    struct rect card = rect_cut_bottom(&area, height);
    ui_card(card, 0);
    ui_text_wrapped(rect_inset(card, margin, margin), text, ui_colors.text, UI_LEFT);
}

static void draw_working(void)
{
    ui_message(ui_screen_area(), UI_ICON_NONE, ui_tr(IMAGEVIEWER_OPENING), folder_name());
    ui_fill(progress_band(), ui_colors.background);
    ui_progress(band_content(progress_band()), view.progress, ui_colors.accent);
}

/* The way past a picture that doesn't show; keys need no buttons for it. */
static void draw_way_on(struct rect *area)
{
    if (!UI_TOUCH || !has_others())
        return;
    struct rect row = ui_cut_buttons(area);
    bool mirrored = ui_mirror_pause();
    ui_icon_button(rect_column(row, 0, 2, ui_metrics.gap), UI_ICON_PREVIOUS, UI_SECONDARY,
                   ID_PREVIOUS);
    ui_icon_button(rect_column(row, 1, 2, ui_metrics.gap), UI_ICON_NEXT, UI_SECONDARY, ID_NEXT);
    ui_mirror_resume(mirrored);
    rect_cut_bottom(area, ui_metrics.gap);
}

/* With keys the header's mark says that Left goes back, but here it shows the
 * picture before when there are others. */
static void draw_trouble_header(struct rect *area)
{
    if (UI_TOUCH || !has_others())
        ui_header(area, folder_name(), false);
    else
        ui_text(rect_inset(rect_cut_top(area, ui_metrics.header), ui_metrics.margin, 0),
                folder_name(), ui_colors.text, UI_LEFT);
}

/* Both are texts' ids; `detail` 0: none */
static void draw_trouble(int title, int detail)
{
    struct rect area = ui_screen_area();
    bool needs_memory = picture_state() == PICTURE_NEEDS_MEMORY;

    draw_trouble_header(&area);
    draw_way_on(&area);
    ui_key_hint(&area, ui_tr(needs_memory ? IMAGEVIEWER_STOP_MUSIC : IMAGEVIEWER_MENU),
                has_others() ? ui_tr(UI_NEXT) : NULL);
    if (needs_memory)
    {
        ui_button(ui_cut_buttons(&area), ui_tr(IMAGEVIEWER_STOP_MUSIC),
                  UI_PRIMARY, ID_STOP_MUSIC);
        rect_cut_bottom(&area, ui_metrics.gap);
    }
    ui_message(area, UI_ICON_FILE, ui_tr(title), detail ? ui_tr(detail) : NULL);
}

static void draw_ready(void)
{
    picture_draw();
    if (view.controls)
        draw_controls();
    else if (!viewer_settings.knows_controls)
        draw_hint();
    else if (view.caption)
        draw_caption();
}

static void picture_screen_draw(void)
{
    switch (picture_state())
    {
    case PICTURE_READY:
        draw_ready();
        break;
    case PICTURE_NEEDS_MEMORY:
        draw_trouble(IMAGEVIEWER_NEEDS_MEMORY, 0);
        break;
    case PICTURE_TOO_LARGE:
        draw_trouble(IMAGEVIEWER_TOO_LARGE, IMAGEVIEWER_TOO_LARGE_DETAIL);
        break;
    case PICTURE_FAILED:
        draw_trouble(IMAGEVIEWER_FAILED, IMAGEVIEWER_FAILED_DETAIL);
        break;
    default:
        draw_working();
        break;
    }
}

/* ---- The menu ---------------------------------------------------------------------------- */

static void open_menu(void)
{
    enum { ENTRY_SLIDESHOW, ENTRY_SETTINGS, ENTRIES };
    const char *const entries[ENTRIES] = {
        [ENTRY_SLIDESHOW] = ui_tr(view.slideshow ? IMAGEVIEWER_STOP_SLIDESHOW
                                                 : IMAGEVIEWER_SLIDESHOW),
        [ENTRY_SETTINGS] = ui_tr(LANG_SETTINGS),
    };
    int first = has_others() ? ENTRY_SLIDESHOW : ENTRY_SETTINGS;
    const struct ui_app_menu menu = {
        .title = ui_tr(IMAGEVIEWER_NAME), .entries = entries + first,
        .count = ENTRIES - first, .help = ui_tr(IMAGEVIEWER_HELP),
    };
    /* Music can be started from the menu, so it gets its memory back. */
    bool reopen = picture_uses_music_memory();

    if (reopen)
        picture_close();
    int chosen = ui_app_menu(&menu);
    if (chosen >= 0)
        chosen += first;
    if (reopen)
    {
        if (view.is_alone)
            picture_screen_open_cover();
        else
            open_current();
    }
    set_pace();                         /* before another screen gets the timer */
    if (chosen == ENTRY_SLIDESHOW)
        toggle_slideshow();
    else if (chosen == ENTRY_SETTINGS)
        ui_push(&settings_screen);
}

/* ---- Events -------------------------------------------------------------------------------- */

/* True for the press that only takes the first-time hint away. */
static bool dismiss_hint(void)
{
    if (viewer_settings.knows_controls || picture_state() != PICTURE_READY)
        return false;
    viewer_settings.knows_controls = true;
    ui_redraw();
    return true;
}

static void toggle_controls(void)
{
    view.controls = !view.controls;
    view.caption = false;
    ui_redraw_rect(top_band());
    ui_redraw_rect(rect_union(controls_band(), caption_band()));
}

static void tap(int x, int y)
{
    bool twice = view.last_tap && TIME_BEFORE(*rb->current_tick, view.last_tap + DOUBLE_TAP_TIME);

    toggle_controls();                  /* the second tap undoes the first */
    view.last_tap = twice ? 0 : *rb->current_tick;
    if (twice && picture_zoom_levels() > 1)
        set_zoom(picture_zoom() ? 0 : 1, x, y);
}

static void drag(const struct ui_event *event)
{
    if (picture_pan(view.touch_x - event->x, view.touch_y - event->y))
        ui_redraw();
    view.touch_x = event->x;
    view.touch_y = event->y;
}

/* 0: the finger moved too little for one, or to look around */
static int swipe_direction(const struct ui_event *event)
{
    return picture_zoom() ? 0 : ui_swipe(event);
}

static bool lift(const struct ui_event *event)
{
    int direction = swipe_direction(event);
    return direction && go_to_other(direction);
}

static bool touch_event(const struct ui_event *event)
{
    switch (event->type)
    {
    case UI_TOUCH_DOWN:
        view.touch_x = event->x;
        view.touch_y = event->y;
        return false;
    case UI_TOUCH_DRAG:
        if (!picture_zoom())
            return false;
        drag(event);
        return true;
    case UI_TOUCH_UP:
        return lift(event);
    case UI_TOUCH_TAP:
        if (picture_state() == PICTURE_READY && !dismiss_hint())
            tap(event->x, event->y);
        return true;
    default:
        return false;
    }
}

static bool look_around(enum ui_event_type key)
{
    int right = LCD_WIDTH / PAN_SHARE, down = LCD_HEIGHT / PAN_SHARE;

    switch (key)
    {
    case UI_KEY_LEFT:  picture_pan(-right, 0); return true;
    case UI_KEY_RIGHT: picture_pan(right, 0);  return true;
    case UI_KEY_UP:    picture_pan(0, -down);  return true;
    case UI_KEY_DOWN:  picture_pan(0, down);   return true;
    case UI_KEY_SELECT:
        set_zoom_in_middle((picture_zoom() + 1) % picture_zoom_levels());
        return true;
    default:
        return false;
    }
}

static bool key_event(const struct ui_event *event)
{
    if (event->repeat)
        return false;
    if (event->type == ui_backward_key())
        return go_to_other(-1);
    if (event->type == ui_onward_key())
        return go_to_other(1);
    switch (event->type)
    {
    case UI_KEY_UP:
        if (picture_state() == PICTURE_READY)
            set_zoom_in_middle(1);
        return true;
    case UI_KEY_DOWN:
        return true;
    case UI_KEY_SELECT:
        if (picture_state() == PICTURE_NEEDS_MEMORY)
            return false;               /* for the button */
        open_menu();
        return true;
    default:
        return false;
    }
}

static bool activate(int id)
{
    switch (id)
    {
    case ID_PREVIOUS:  go_to_other(-1); break;
    case ID_NEXT:      go_to_other(1); break;
    case ID_ZOOM_IN:   set_zoom_in_middle(picture_zoom() + 1); break;
    case ID_ZOOM_OUT:  set_zoom_in_middle(picture_zoom() - 1); break;
    case ID_SLIDESHOW: toggle_slideshow(); break;
    case ID_STOP_MUSIC:
        picture_stop_music();
        set_pace();
        ui_redraw();
        break;
    }
    return true;
}

/* Left goes back where there is no other picture. */
static bool leads_out(enum ui_event_type key)
{
    return key == UI_KEY_BACK || (key == ui_backward_key() && !has_others());
}

static bool picture_screen_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU || event->type == UI_KEY_SELECT_LONG)
    {
        open_menu();
        return true;
    }
    if (event->type == UI_ACTIVATE)
        return activate(event->target);
    if (event->type >= UI_TOUCH_DOWN)
        return touch_event(event);
    if (dismiss_hint() && !leads_out(event->type))
        return true;
    if (picture_state() == PICTURE_READY && picture_zoom() && look_around(event->type))
        return true;
    return key_event(event);
}

/* ---- Time passing ------------------------------------------------------------------------ */

/* What was pressed or swiped meanwhile leads to another picture, or out. */
static bool leads_away(const struct ui_event *event)
{
    if (event->type == ui_backward_key())
        return !event->repeat;
    if (event->type == ui_onward_key())
        return !event->repeat && has_others();
    switch (event->type)
    {
    case UI_TOUCH_UP:
        return has_others() && swipe_direction(event);
    case UI_TOUCH_TAP:
        return view.controls;
    default:
        return false;
    }
}

/* It comes much more often than the bar has to be drawn: without a touchscreen
 * the core drops a press while the one before waits. */
static bool on_progress(int permille)
{
    if (is_due(view.next_bar))
    {
        view.next_bar = *rb->current_tick + HZ / 10;
        view.progress = permille;
        ui_redraw_rect(progress_band());
        ui_draw_now();
    }
    return ui_wants_away(leads_away);
}

/* Goes on from a picture that can't be shown, while the one before stays on
 * the display. The slideshow ends if that is true of all in the folder. */
static bool skip_slide(void)
{
    if (picture_state() == PICTURE_READY)
        view.skipped = 0;
    else if (++view.skipped < folder_count())
        return go_to_other(1);
    else
        view.slideshow = false;
    return false;
}

static void work_on_picture(void)
{
    bool is_new = !picture_zoom_levels();

    view.next_bar = *rb->current_tick + HZ / 4;     /* a short wait needs none */
    picture_work(on_progress);
    if (picture_state() == PICTURE_WORKING)
        return;                         /* what stopped it comes first */
    if (view.slideshow && skip_slide())
        return;
    if (is_new)
    {
        view.caption = viewer_settings.captions && !view.is_alone;
        view.caption_end = *rb->current_tick + CAPTION_TIME;
    }
    view.next_frame = *rb->current_tick + picture_frame_delay();
    start_slide();
    set_pace();
    ui_redraw();
}

static void picture_screen_tick(void)
{
    if (picture_state() == PICTURE_WORKING)
    {
        work_on_picture();
        return;
    }
    if (view.caption && is_due(view.caption_end))
    {
        view.caption = false;
        ui_redraw_rect(caption_band());
        set_pace();
    }
    if (view.slideshow && is_due(view.next_slide) && go_to_other(1))
        return;
    if (picture_frame_delay() && is_due(view.next_frame))
    {
        picture_next_frame();
        view.next_frame = *rb->current_tick + picture_frame_delay();
        ui_redraw();
    }
}

const struct ui_screen picture_screen = {
    .name = "picture", .enter = set_pace, .draw = picture_screen_draw,
    .event = picture_screen_event, .tick = picture_screen_tick, .keep_awake = true };

/* ---- Opening ----------------------------------------------------------------------------- */

void picture_screen_open(const char *path, bool alone)
{
    view.is_alone = alone;
    alone ? folder_open_alone(path) : folder_open(path);
    open_current();
}

bool picture_screen_open_cover(void)
{
#ifdef HAVE_ALBUMART
    static const enum image_type types[] = {
        [AA_TYPE_BMP] = IMAGE_BMP, [AA_TYPE_PNG] = IMAGE_PNG, [AA_TYPE_JPG] = IMAGE_JPEG };
    static char path[MAX_PATH];
    struct mp3entry *song = rb->audio_current_track();

    if (!song)
        return false;
    view.is_alone = true;
    unsigned kind = song->albumart.type;
    enum image_type type = kind > AA_TYPE_UNKNOWN && kind < ARRAYLEN(types)
                         ? types[kind] : IMAGE_UNKNOWN;
    bool inside = type != IMAGE_UNKNOWN
               && rb->global_settings->album_art != AA_PREFER_IMAGE_FILE;
    if (!inside && rb->search_albumart_files(song, "", path, sizeof(path)))
    {
        folder_open_alone(path);
        picture_open(path);
        return true;
    }
    if (type == IMAGE_UNKNOWN)
        return false;
    folder_open_alone(song->path);
    picture_open_inside(song->path, song->albumart.pos, song->albumart.size, type);
    return true;
#else
    return false;
#endif
}
