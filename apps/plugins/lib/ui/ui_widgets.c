/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_internal.h"

/* ---- the title bar ---- */

#if UI_TOUCH
static void round_button(struct rect r, enum ui_icon icon, ui_color fill,
                         ui_color color, int id)
{
    int radius = MIN(r.w, r.h) / 2;

    ui_target(r, id);
    if (ui_is_pressed(id))
        fill = ui_pressed_fill(fill);
    ui_circle(rect_mid_x(r), rect_mid_y(r), radius, fill);
    if (ui_is_focused(id))
        ui_ring(rect_mid_x(r), rect_mid_y(r), radius, 2, ui_colors.accent);
    ui_icon(rect_centered(r, radius, radius), icon, color);
}
#endif

#if UI_TOUCH
static int header_button_size(void)
{
    /* two of them on a watch-sized panel leave room for the title */
    return MIN(MIN(ui_metrics.target, ui_metrics.header) - 4, LCD_WIDTH / 5);
}

struct rect ui_header_room(struct rect *area, const char *title)
{
    struct rect bar = rect_cut_top(area, ui_metrics.header);
    int button = header_button_size();
    /* the round buttons at its ends reach higher than its text */
    struct rect ends = ui_inside_corners(rect_centered(bar, bar.w, button),
                                         button / 2);

    bar.x = ends.x;
    bar.w = ends.w;
    round_button(rect_cut_left(&bar, button), UI_ICON_BACK,
                 ui_colors.surface, ui_colors.text, UI_ID_BACK);
    rect_cut_left(&bar, ui_metrics.gap);
    if (UI_SPEECH && title)
        ui_speech_heading(title);
    return bar;
}
#endif

void ui_header_action(struct rect *area, const char *title, bool menu,
                      enum ui_icon action, int action_id)
{
#if UI_TOUCH
    struct rect bar = ui_header_room(area, NULL);
    int button = header_button_size();

    if (menu) {
        round_button(rect_cut_right(&bar, button), UI_ICON_MORE,
                     ui_colors.surface, ui_colors.text, UI_ID_MENU);
        rect_cut_right(&bar, ui_metrics.gap);
    }
    if (action != UI_ICON_NONE) {
        round_button(rect_cut_right(&bar, button), action, ui_colors.surface,
                     ui_colors.text, action_id);
        rect_cut_right(&bar, ui_metrics.gap);
    }
#else
    struct rect bar = ui_bar_inside_corners(rect_cut_top(area,
                                                         ui_metrics.header));

    (void)menu;
    (void)action;
    (void)action_id;
    /* with a large font the words may be worth more than Back's mark */
    if (!ui_has_large_font() ||
        ui_text_width(title) <= bar.w - ui_metrics.icon - ui_metrics.gap) {
        /* Left doesn't go back on a grid */
        if (!ui_current()->grid)
            ui_icon(rect_cut_left(&bar, ui_metrics.icon), UI_ICON_BACK,
                    ui_colors.text);
        rect_cut_left(&bar, ui_metrics.gap);
    }
#endif
    if (UI_SPEECH && ui_speech_heading(title))
        return;
    ui_text(bar, title, ui_colors.text, UI_LEFT);
}

void ui_header(struct rect *area, const char *title, bool menu)
{
    ui_header_action(area, title, menu, UI_ICON_NONE, 0);
}

/* ---- the longer or the shorter text ---- */

/* What is said has room for the longer one */
static bool is_shorter_wanted(void)
{
    return (UI_TIGHT || ui_has_large_font()) &&
           !(UI_SPEECH && ui_speech_reads());
}

const char *ui_line_that_fits(int width, const char *text,
                              const char *shorter)
{
    return is_shorter_wanted() && ui_text_least_width(text) > width ? shorter
                                                                    : text;
}

const char *ui_words_that_fit(struct rect r, const char *text,
                              const char *shorter)
{
    return is_shorter_wanted() && ui_text_wrapped_height(r.w, text) > r.h
           ? shorter : text;
}

#if !UI_TOUCH
/* A key's mark and what it does; returns the width used */
#define HINT_MARK MAX(ui_metrics.text / 2, 6)

static int key_hint_width(const char *label)
{
    return HINT_MARK + 4 + ui_text_width(label);
}

static int key_hint(struct rect r, bool is_select, const char *label)
{
    int mark = HINT_MARK;
    struct rect mark_area = rect_cut_left(&r, mark);

    if (is_select)
        ui_circle(rect_mid_x(mark_area), rect_mid_y(mark_area), mark / 2,
                  ui_colors.accent);
    else
        ui_icon(rect_centered(mark_area, mark + 2, mark + 2), UI_ICON_FORWARD,
                ui_colors.accent);
    rect_cut_left(&r, 4);
    ui_text(r, label, ui_colors.text, UI_LEFT);
    return key_hint_width(label);
}
#endif

const char *ui_hint_that_fits(const char *text, const char *shorter)
{
#if !UI_TOUCH
    struct rect area = ui_screen_area();
    struct rect strip = ui_bar_inside_corners(ui_cut_key_hint(&area));

    return ui_line_that_fits(strip.w - key_hint_width(""), text, shorter);
#else
    (void)shorter;
    return text;
#endif
}

#if !UI_TOUCH
/* What they lack is shared by both; if that isn't enough the second is only
 * its mark */
static void draw_narrow_hints(struct rect strip, const char *select,
                              const char *right)
{
    int marks = 2 * key_hint_width("") + ui_metrics.gap;
    int first = ui_text_width(select), both = first + ui_text_width(right);
    int room = strip.w - marks;

    if (ui_text_least_width(select) + ui_text_least_width(right) > room)
        right = "";
    else
        first = MIN(first, room * first / both);
    key_hint(rect_cut_left(&strip, key_hint_width("") + MIN(first, room)),
             true, select);
    rect_cut_left(&strip, ui_metrics.gap);
    key_hint(strip, false, right);
}
#endif

static struct rect hint_strip;

void ui_hint_forget(void)
{
    hint_strip.w = 0;
}

void ui_hint_redraw(void)
{
    ui_damage_add(hint_strip);
}

void ui_key_hint(struct rect *area, const char *select, const char *right)
{
#if UI_TOUCH
    (void)area;
    (void)select;
    (void)right;
#else
    struct rect strip = ui_cut_key_hint(area);

    hint_strip = (struct rect){ 0, strip.y, LCD_WIDTH, strip.h };
    ui_fill(hint_strip, ui_colors.surface);
    strip = ui_bar_inside_corners(strip);
    if (UI_SPEECH && ui_speech_reads()) {
        ui_speech_hint(select, right);
        return;
    }
    if (select && right && ui_has_large_font() &&
        key_hint_width(select) + key_hint_width(right) + ui_metrics.margin >
        strip.w) {
        draw_narrow_hints(strip, select, right);
        return;
    }
    if (select)
        rect_cut_left(&strip, key_hint(strip, true, select) +
                              ui_metrics.margin);
    /* closer to the first if it would be cut otherwise */
    if (right && (UI_SMALL || key_hint_width(right) + ui_metrics.margin <=
                              strip.w))
        rect_cut_left(&strip, select ? ui_metrics.margin : 0);
    if (right)
        key_hint(strip, false, right);
#endif
}

void ui_key_hint_if_room(struct rect *area, const char *select)
{
    if (!ui_has_few_lines())
        ui_key_hint(area, select, NULL);
}

/* ---- buttons ---- */

struct button_look { ui_color fill, label; bool outlined; };

static struct button_look button_look(enum ui_button_style style)
{
    switch (style) {
    case UI_PRIMARY:
        return (struct button_look){ ui_colors.accent, ui_colors.on_accent,
                                     false };
    case UI_POSITIVE:
        return (struct button_look){ ui_colors.positive, ui_colors.on_accent,
                                     false };
    case UI_NEGATIVE:
        return (struct button_look){ ui_colors.background, ui_colors.negative,
                                     true };
    default:
        return (struct button_look){ ui_colors.surface_high, ui_colors.text,
                                     false };
    }
}

static struct button_look draw_button_shape(struct rect r,
                                            enum ui_button_style style, int id)
{
    struct button_look look = button_look(style);
    int radius = ui_button_radius(r.h);

    ui_target(r, id);
    if (ui_is_pressed(id))
        look.fill = look.outlined ? ui_mix(look.fill, look.label, 25)
                                  : ui_pressed_fill(look.fill);
    ui_fill_round(r, radius, look.fill);
    if (look.outlined)
        ui_outline_round(r, radius, 2, look.label);
    if (ui_is_focused(id)) {
        /* a gap keeps the ring apart from a button of its colour */
        ui_outline_round(r, radius, 2, ui_colors.accent);
        ui_outline_round(rect_inset(r, 2, 2), radius - 2, 2,
                         ui_colors.background);
    }
    return look;
}

struct rect ui_cut_button_row(struct rect *area)
{
    struct rect row;

    if (!UI_TOUCH)                      /* clear of the edge of the glass */
        rect_cut_bottom(area, ui_metrics.margin / 2);
    row = ui_cut_buttons(area);
    rect_cut_bottom(area, ui_metrics.gap);
    return row;
}

#define BUTTON_INSET 4

void ui_button(struct rect r, const char *label, enum ui_button_style style,
               int id)
{
    struct button_look look = draw_button_shape(r, style, id);
    int most = r.h / ui_metrics.text;           /* lines */

    r = rect_inset(r, BUTTON_INSET, 0);
    if (ui_has_large_font() && most > 1 && ui_text_least_width(label) > r.w) {
        int height = MIN(ui_text_wrapped_height(r.w, label), r.h);
        ui_text_wrapped(rect_centered(r, r.w, height), label, look.label,
                        UI_CENTER);
    } else
        ui_text(r, label, look.label, UI_CENTER);
}

static int least_button_width(const char *label)
{
    return ui_text_least_width(label) + 2 * BUTTON_INSET;
}

void ui_buttons_in(struct rect row, struct ui_choice first,
                   struct ui_choice second)
{
    int room = row.w - ui_metrics.gap;
    int least = least_button_width(first.label);
    int others = least_button_width(second.label);
    struct rect left = rect_column(row, 0, 2, ui_metrics.gap);

    if (ui_has_large_font() && MAX(least, others) > room / 2) {
        left = rect_cut_left(&row, room * least / (least + others));
        rect_cut_left(&row, ui_metrics.gap);
    } else
        row = rect_column(row, 1, 2, ui_metrics.gap);
    ui_button(left, first.label, first.style, first.id);
    ui_button(row, second.label, second.style, second.id);
}

void ui_button_pair(struct rect *area, struct ui_choice first,
                    struct ui_choice second)
{
    struct rect row = ui_cut_buttons(area);

    if (!ui_has_large_font() ||
        least_button_width(first.label) + least_button_width(second.label) +
        ui_metrics.gap <= row.w) {
        ui_buttons_in(row, first, second);
        return;
    }
    rect_cut_bottom(area, ui_metrics.gap / 2);
    ui_button(ui_cut_buttons(area), first.label,
              first.style, first.id);
    ui_button(row, second.label, second.style, second.id);
}

void ui_icon_button(struct rect r, enum ui_icon icon,
                    enum ui_button_style style, int id)
{
    struct button_look look = draw_button_shape(r, style, id);
    int size = MIN(MIN(r.w, r.h) * 3 / 5, ui_metrics.icon * 3 / 2);

    ui_icon(rect_centered(r, size, size), icon, look.label);
}

#define SEGMENT_INSET 2

/* Equal parts; with a large font on a tight screen, where one of the labels
 * would be cut off, what the labels leave is shared out instead */
static struct rect segment_rect(struct rect r, const char *const *labels,
                                int i, int count)
{
    struct rect segment = rect_column(r, i, count, 0);
    int place = ui_mirrored ? count - 1 - i : i;        /* from the left */
    int before = 0, all = 0, widest = 0;

    if (!UI_TIGHT && !ui_has_large_font())
        return segment;
    for (int j = 0; j < count; j++) {
        int width = ui_text_width(labels[j]);

        before += (ui_mirrored ? j > i : j < i) ? width : 0;
        all += width;
        widest = MAX(widest, width);
    }
    if (widest <= segment.w - 2 * SEGMENT_INSET || all > r.w)
        return segment;
    segment.x = r.x + before + (r.w - all) * place / count;
    segment.w = ui_text_width(labels[i]) + (r.w - all) / count;
    return segment;
}

/* Where a finger would cover more than one of the parts */
static bool are_too_narrow(struct rect r, const char *const *labels, int count)
{
    for (int i = 0; UI_TIGHT_TOUCH && count > 2 && i < count; i++)
        if (segment_rect(r, labels, i, count).w < ui_metrics.target * 3 / 4)
            return true;
    return false;
}

/* An arrow of a stepper: it chooses the option with this id */
static void step_arrow(struct rect half, bool is_next, const char *value,
                       int id)
{
    int size = MIN(ui_metrics.icon, half.w / 2);
    struct rect mark = is_next ? rect_cut_right(&half, size)
                               : rect_cut_left(&half, size);

    ui_icon(rect_centered(mark, size, size),
            is_next ? UI_ICON_FORWARD : UI_ICON_BACK,
            ui_is_focused(id) ? ui_colors.accent : ui_colors.text);
    ui_name(id, is_next ? "Next" : "Previous");
    if (UI_SPEECH)
        ui_speech_value(half, value);
}

/* The one that is selected, between arrows to the options beside it */
static void draw_stepper(struct rect r, const char *const *labels, int count,
                         int selected, int first_id)
{
    static int focused_side = 1;
    const int ids[] = { first_id + (selected + count - 1) % count,
                        first_id + (selected + 1) % count };
    int radius = ui_button_radius(r.h);

    /* What an arrow chose isn't a target any more: the focus stays on the
     * arrow, which now leads to the option after that */
    if (ui_focus() == first_id + selected)
        ui_set_focus(ids[focused_side]);
    ui_fill_round(r, radius, ui_colors.surface);
    for (int side = 0; side < 2; side++) {
        struct rect half = rect_column(r, side, 2, 0);

        ui_target(half, ids[side]);
        half = rect_inset(half, SEGMENT_INSET, SEGMENT_INSET);
        if (ui_is_pressed(ids[side]) || ui_is_focused(ids[side]))
            ui_fill_round(half, radius - 2, ui_colors.surface_high);
        if (ui_focus() == ids[side])
            focused_side = side;
        step_arrow(rect_inset(half, SEGMENT_INSET, 0), side == 1,
                   labels[selected], ids[side]);
    }
    if (!ui_is_read())
        ui_text(rect_inset(r, ui_metrics.icon, 0), labels[selected],
                ui_colors.accent, UI_CENTER);
}

bool ui_segments(struct rect r, const char *const *labels, int count,
                 int selected, int first_id)
{
    int radius = ui_button_radius(r.h);

    if (are_too_narrow(r, labels, count)) {
        draw_stepper(r, labels, count, selected, first_id);
        return true;
    }
    ui_fill_round(r, radius, ui_colors.surface);
    for (int i = 0; i < count; i++) {
        struct rect column = segment_rect(r, labels, i, count);
        struct rect segment = rect_inset(column, SEGMENT_INSET, SEGMENT_INSET);
        int id = first_id + i;

        ui_target(segment, id);
        if (i == selected)
            ui_fill_round(segment, radius - 2, ui_colors.accent);
        else if (ui_is_pressed(id))
            ui_fill_round(segment, radius - 2, ui_colors.surface_high);
        if (ui_is_focused(id))
            ui_outline_round(segment, radius - 2, 2, ui_colors.text);
        if (UI_TIGHT_TOUCH || (UI_TOUCH && ui_has_large_font()))
            /* not up to the round ends */
            column = rect_inset(column, UI_TIGHT_TOUCH ? ui_metrics.gap / 2
                                                       : SEGMENT_INSET, 0);
        ui_text(column, labels[i],
                i == selected ? ui_colors.on_accent : ui_colors.text,
                UI_CENTER);
        if (UI_SPEECH && i == selected)
            ui_speech_value(segment, "On");
    }
    return false;
}

/* ---- surfaces ---- */

void ui_card(struct rect r, int id)
{
    ui_target(r, id);
    ui_fill_round(r, ui_metrics.radius,
                  ui_is_pressed(id) ? ui_colors.surface_high
                                    : ui_colors.surface);
    if (ui_is_focused(id))
        ui_outline_round(r, ui_metrics.radius, 2, ui_colors.accent);
}

static bool is_digits(const char *text)
{
    for (; *text; text++)
        if (!rb->strchr("0123456789:.,-+%/ ", *text))
            return false;
    return true;
}

void ui_tile(struct rect r, const char *label, const char *value,
             ui_color color, int id)
{
    int edge = UI_SMALL ? 2 : 3;

    ui_card(r, id);
    struct rect side = rect_inset(r, 0, ui_metrics.radius);
    ui_fill(rect_cut_left(&side, edge), color);

    r = rect_inset(r, 0, ui_metrics.gap * 3 / 4);
    rect_cut_left(&r, edge + ui_metrics.gap);
    rect_cut_right(&r, ui_metrics.gap / 2);
    ui_text(rect_cut_top(&r, ui_metrics.text), label, ui_colors.text_dim,
            UI_LEFT);
    if (is_digits(value)) {
        /* tiles side by side: digits of one height, on one line */
        r = rect_inset(r, 0, 2);
        int height = MIN(ui_digits_fit(r.w, r.h, value),
                         ui_digits_fit(r.w, r.h, "00:00"));
        ui_digits(rect_cut_bottom(&r, height), value, color, UI_LEFT);
    } else
        ui_text(r, value, color, UI_LEFT);
}

void ui_toggle(struct rect r, bool on)
{
    int height = MIN(r.h, UI_SMALL ? 10 : 24), width = height * 7 / 4;
    struct rect track = rect_centered(r, width, height);
    int knob = height / 2 - 2;
    int knob_x = on != ui_mirrored ? rect_right(track) - height / 2
                                   : track.x + height / 2;

    if (UI_SPEECH)
        ui_speech_value(r, on ? "On" : "Off");
    ui_fill_round(track, height / 2,
                  on ? ui_colors.accent : ui_colors.outline);
    ui_circle(knob_x, rect_mid_y(track), knob,
              on ? ui_colors.on_accent : ui_colors.text_dim);
}

void ui_progress(struct rect r, int permille, ui_color color)
{
    struct rect done = r;

    done.w = r.w * ui_clamp(permille, 0, 1000) / 1000;
    ui_fill_round(r, r.h / 2, ui_colors.outline);
    if (done.w > 0)
        ui_fill_round(done, r.h / 2, color);
}

void ui_page_dots(struct rect r, int current, int count)
{
    int radius = UI_SMALL ? 2 : 3, spacing = radius * 5;
    int x = rect_mid_x(r) - (count - 1) * spacing / 2;

    for (int i = 0; i < count; i++, x += spacing)
        ui_circle(x, rect_mid_y(r), radius,
                  i == current ? ui_colors.accent : ui_colors.outline);
}

void ui_message(struct rect r, enum ui_icon icon, const char *title,
                const char *detail)
{
    int gap = ui_metrics.gap, room = r.h + ui_metrics.text / 8;
    int icon_size = icon == UI_ICON_NONE ? 0 : ui_metrics.icon * 2;
    int title_height = ui_text_wrapped_height(r.w, title);
    int detail_height = detail ? ui_text_wrapped_height(r.w, detail) : 0;
    int above = gap;

    if (icon_size + above + title_height + gap + detail_height > room) {
        /* the words are worth more */
        if (ui_is_short_of_room()) {
            title_height = ui_text_wrapped_least_height(r.w, title);
            if (r.h < title_height)
                return;
        }
        if (detail)
            detail_height = ui_text_wrapped_least_height(r.w, detail);
        if (title_height + gap + detail_height <= room)
            icon_size = above = 0;
        else {                          /* half of it says less than none */
            if (detail)
                ui_fit_lines_left(r, detail, detail);
            detail_height = 0;
            if (!ui_is_read())
                detail = NULL;
            title_height = MIN(ui_text_wrapped_height(r.w, title), r.h);
            if (icon_size + above + title_height > room)
                icon_size = above = 0;
        }
        if (!icon_size)
            icon = UI_ICON_NONE;
    }
    int total = icon_size + above + title_height + gap + detail_height;
    struct rect block = rect_centered(r, r.w, MIN(total, r.h));

    ui_icon(rect_cut_top(&block, icon_size), icon, ui_colors.text_dim);
    rect_cut_top(&block, above);
    struct rect title_area = rect_cut_top(&block, title_height);
    if (!UI_SPEECH || !ui_speech_heading(title))
        ui_text_wrapped(title_area, title, ui_colors.text, UI_CENTER);
    rect_cut_top(&block, gap);
    if (detail)
        ui_text_wrapped(block, detail, ui_colors.text_dim, UI_CENTER);
}

/* ---- slider ---- */

static struct rect slider_track(struct rect area)
{
    int knob = UI_SMALL ? 4 : 10;       /* its centre stays on the track */

    return rect_centered(area, area.w - 2 * knob, UI_SMALL ? 2 : 4);
}

static void say_slider(const struct ui_slider *slider)
{
    char value[12];

    rb->snprintf(value, sizeof(value), "%d", slider->value);
    ui_speech_value(slider->area, value);
}

void ui_slider(struct rect r, struct ui_slider *slider)
{
    struct rect track = slider_track(r), filled = track;
    int range = MAX(slider->max - slider->min, 1);
    bool active = ui_is_pressed(slider->id) || ui_is_focused(slider->id);
    int knob = (UI_SMALL ? 3 : 8) + (active ? 2 : 0);

    slider->area = r;
    ui_target(r, slider->id);
    if (UI_SPEECH)
        say_slider(slider);
    filled.w = track.w * (slider->value - slider->min) / range;
    ui_fill_round(track, track.h / 2, ui_colors.outline);
    ui_fill_round(filled, track.h / 2, ui_colors.accent);
    if (active)
        ui_circle_alpha(rect_right(filled), rect_mid_y(track), knob * 3 / 2,
                        ui_colors.accent, 70);
    ui_circle(rect_right(filled), rect_mid_y(track), knob, ui_colors.accent);
}

static void slider_set(struct ui_slider *slider, int value)
{
    slider->value = ui_clamp(value, slider->min, slider->max);
    ui_redraw();
}

static void slider_set_from(struct ui_slider *slider, int x)
{
    struct rect track = slider_track(slider->area);
    int steps = (slider->max - slider->min) / slider->step;
    int step = ((x - track.x) * steps + track.w / 2) / track.w;

    slider_set(slider, slider->min + ui_clamp(step, 0, steps) * slider->step);
}

/* true: the finger was on it. A touch without a drag ends in UI_ACTIVATE. */
static bool slider_released(struct ui_slider *slider)
{
    bool was_held = slider->is_held;

    slider->is_held = false;
    return was_held;
}

bool ui_slider_event(struct ui_slider *slider, const struct ui_event *event)
{
    int direction = event->type == UI_KEY_RIGHT ? 1 : -1;
    int next = slider->value +
               direction * slider->step * (event->repeat > 8 ? 5 : 1);
    int end = direction > 0 ? slider->max : slider->min;

    switch (event->type) {
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        /* at the end the key is free to go back; but not while held */
        if (event->type == ui_backward_key() && slider->value == end)
            return event->repeat > 0 && ui_is_focused(slider->id);
        if (!ui_is_focused(slider->id))
            return false;
        slider_set(slider, next);
        return true;
    case UI_TOUCH_DOWN:
    case UI_TOUCH_DRAG:
        slider->is_held = rect_contains(slider->area, event->start_x,
                                        event->start_y);
        if (slider->is_held)
            slider_set_from(slider, event->x);
        return slider->is_held;
    case UI_TOUCH_UP:
    case UI_ACTIVATE:
        return slider_released(slider);
    default:
        return false;
    }
}

/* ---- toast ---- */

static struct { char text[UI_TOAST_SIZE]; long until; bool shown; } toast;

static void show_toast(const char *text, long ticks)
{
    if (!ui_utf8_copy(toast.text, text, sizeof(toast.text)))
        ui_log_limit("ui_toast");
    toast.until = *rb->current_tick + ticks;
    toast.shown = true;
    ui_redraw();
    if (ui_speaks())
        ui_speech_say_shown(text);
}

void ui_toast(const char *text)
{
    show_toast(text, 3 * HZ / 2);
}

void ui_toast_long(const char *text)
{
    show_toast(text, 5 * HZ);
}

int ui_toast_ticks_left(void)
{
    if (!toast.shown)
        return -1;
    if (TIME_AFTER(*rb->current_tick, toast.until)) {
        toast.shown = false;
        ui_redraw();
        return 0;
    }
    return toast.until - *rb->current_tick + 1;
}

struct rect ui_toast_area(void)
{
    struct rect area = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    int width = MIN(ui_text_width(toast.text) + 4 * ui_metrics.gap,
                    LCD_WIDTH - 2 * ui_metrics.margin);
    int height = ui_metrics.text + 2 * ui_metrics.gap;

    if (!toast.shown)
        return (struct rect){ 0, 0, 0, 0 };
    /* a long text or a large font: in as many lines as it takes */
    if (ui_text_width(toast.text) > width - 2 * ui_metrics.gap)
        height = ui_text_wrapped_height(width - 2 * ui_metrics.gap,
                                        toast.text) + 2 * ui_metrics.gap;
    /* above a row of buttons at the bottom */
    rect_cut_bottom(&area, ui_metrics.hint + ui_metrics.margin +
                           ui_metrics.button + ui_metrics.gap);
    if (height > area.h)                /* narrower, then */
        height = MIN(ui_text_wrapped_least_height(width - 2 * ui_metrics.gap,
                                                  toast.text) +
                     2 * ui_metrics.gap, area.h);
    return rect_centered(rect_cut_bottom(&area, height), width, height);
}

void ui_toast_draw(void)
{
    struct rect area = ui_toast_area();
    int one_line = ui_metrics.text + 2 * ui_metrics.gap;

    if (rect_is_empty(area))
        return;
    ui_fill_round(area, one_line / 2, ui_colors.text);
    area = rect_inset(area, ui_metrics.gap, 0);
    if (area.h > one_line)
        ui_text_wrapped(rect_inset(area, 0, ui_metrics.gap), toast.text,
                        ui_colors.background, UI_CENTER);
    else
        ui_text(area, toast.text, ui_colors.background, UI_CENTER);
}
