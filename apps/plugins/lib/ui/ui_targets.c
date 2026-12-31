/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What can be tapped or focused on the screen as it was last drawn. */
#include "ui_internal.h"

#define MAX_TARGETS 64

struct target { short x, y, w, h; int id; };    /* small: there are many */

/* The first `old_count` are of before the draw that is running */
static struct target targets[MAX_TARGETS];
static int target_count, old_count;
static int pressed_id, focused_id;
static bool focus_shown = !UI_TOUCH;

static void remove_target(int index)
{
    target_count--;
    memmove(&targets[index], &targets[index + 1],
            (target_count - index) * sizeof(targets[0]));
    if (index < old_count)
        old_count--;
}

void ui_targets_forget(void)
{
    target_count = old_count = 0;
}

void ui_targets_begin(void)
{
    old_count = target_count;
    ui_fit_screen(false);
}

/* Of ui_target_out_of_view(): nothing on the screen shows that it is there */
static bool is_out_of_view(const struct target *target)
{
    return target->w == 0;
}

static bool middle_is_in(const struct target *target, struct rect r)
{
    return rect_contains(r, target->x + target->w / 2,
                         target->y + target->h / 2);
}

void ui_targets_drawn(struct rect part)
{
    for (int i = old_count - 1; i >= 0; i--)
        if (is_out_of_view(&targets[i]) || middle_is_in(&targets[i], part))
            remove_target(i);
    old_count = 0;
}

void ui_targets_move(struct rect r, int dx, int dy)
{
    for (int i = 0; i < target_count; i++)
        if (middle_is_in(&targets[i], r)) {
            targets[i].x += dx;
            targets[i].y += dy;
        }
}

static void remove_old(int id)
{
    for (int i = old_count - 1; i >= 0; i--)
        if (targets[i].id == id)
            remove_target(i);
}

static void add_target(struct rect r, int id)
{
    if (id == 0)
        return;
    remove_old(id);
    if (target_count == MAX_TARGETS && old_count > 0)
        remove_target(0);
    if (target_count == MAX_TARGETS)
        ui_log_limit("ui_target");
    else
        targets[target_count++] = (struct target){ r.x, r.y, r.w, r.h, id };
}

void ui_target(struct rect r, int id)
{
    int dx = MAX(ui_metrics.target - r.w, 0) / 2;
    int dy = MAX(ui_metrics.target - r.h, 0) / 2;

    add_target(rect_inset(r, -dx, -dy), id);
    if (UI_SPEECH)
        ui_speech_target(r, id);
}

void ui_target_out_of_view(int x, int y, int id)
{
    add_target((struct rect){ x, y, 0, 0 }, id);
}

static struct rect area_of(const struct target *target)
{
    return (struct rect){ target->x, target->y, target->w, target->h };
}

static const struct target *find(int id)
{
    for (int i = 0; i < target_count; i++)
        if (targets[i].id == id)
            return &targets[i];
    return NULL;
}

#if UI_SPEECH
bool ui_has_targets(void)
{
    for (int i = 0; i < target_count; i++)
        if (targets[i].id > 0)
            return true;
    return false;
}
#endif

static void redraw_target(int id)
{
    const struct target *target = find(id);

    if (target)
        ui_damage_add(rect_inset(area_of(target), -2, -2));
}

static bool is_within(struct rect inner, struct rect outer)
{
    return rect_contains(outer, inner.x, inner.y) &&
           rect_contains(outer, rect_right(inner) - 1, rect_bottom(inner) - 1);
}

/* How far from the middle, 0..100 in each direction */
static int off_middle(struct rect r, int x, int y)
{
    return abs(x - rect_mid_x(r)) * 100 / r.w +
           abs(y - rect_mid_y(r)) * 100 / r.h;
}

/* A target within another (a switch in a row) comes first; where the widened
 * edges of two neighbours overlap, the nearer */
int ui_target_at(int x, int y)
{
    const struct target *best = NULL;
    struct rect best_area = { 0, 0, 0, 0 };

    for (int i = 0; i < target_count; i++) {
        struct rect r = area_of(&targets[i]);

        if (!rect_contains(r, x, y))
            continue;
        if (!best || is_within(r, best_area) ||
            (!is_within(best_area, r) &&
             off_middle(r, x, y) <= off_middle(best_area, x, y))) {
            best = &targets[i];
            best_area = r;
        }
    }
    return best ? best->id : 0;
}

/* ---- pressed ---- */

void ui_set_pressed(int id)
{
    if (id == pressed_id)
        return;
    redraw_target(pressed_id);
    pressed_id = id;
    redraw_target(pressed_id);
}

int ui_pressed(void)
{
    return pressed_id;
}

bool ui_is_pressed(int id)
{
    return id != 0 && id == pressed_id;
}

/* ---- the focus ---- */

bool ui_is_focused(int id)
{
    return focus_shown && id != 0 && id == focused_id;
}

int ui_focus(void)
{
    return focused_id;
}

void ui_set_focus(int id)
{
    if (id == focused_id)
        return;
    redraw_target(focused_id);
    focused_id = id;
    redraw_target(focused_id);
    ui_hint_redraw();
    if (UI_SPEECH)
        ui_speech_look(false);
}

void ui_set_focus_only(int id)
{
    ui_set_focus(id);
    ui_damage_is_all();
}

bool ui_focus_shown(void)
{
    return focus_shown;
}

void ui_show_focus(bool show)
{
    if (show == focus_shown)
        return;
    focus_shown = show;
    redraw_target(focused_id);
}

/* A focus on nothing goes to the first of the app's own targets (the
 * library's have negative ids) */
void ui_targets_end(void)
{
    if (find(focused_id))
        return;
    for (int i = 0; i < target_count; i++)
        if (targets[i].id > 0) {
            ui_set_focus(targets[i].id);
            return;
        }
}

/* How far apart two spans are: 0 where they overlap */
static int gap_between(int start_a, int end_a, int start_b, int end_b)
{
    return MAX(MAX(start_a - end_b, start_b - end_a), 0);
}

/* The distance to go from one target to another in a direction, or -1 if it
 * isn't that way. Something straight ahead beats something nearer to the
 * side. */
static int distance_towards(struct rect from, struct rect to,
                            enum ui_event_type direction)
{
    int across = rect_mid_x(to) - rect_mid_x(from);
    int down = rect_mid_y(to) - rect_mid_y(from);
    bool vertical = direction == UI_KEY_UP || direction == UI_KEY_DOWN;
    bool backwards = direction == UI_KEY_UP || direction == UI_KEY_LEFT;
    int ahead = vertical ? down : across;
    int aside = vertical
        ? gap_between(from.x, rect_right(from), to.x, rect_right(to)) * 4 +
          abs(across) / 4
        : gap_between(from.y, rect_bottom(from), to.y, rect_bottom(to)) * 4 +
          abs(down) / 4;

    if (backwards)
        ahead = -ahead;
    if (ahead <= 0)
        return -1;
    /* Left and Right stay in the row */
    if (!vertical && gap_between(from.y, rect_bottom(from), to.y,
                                 rect_bottom(to)) > 0)
        return -1;
    return ahead + aside;
}

static const struct target *neighbour(struct rect from,
                                      enum ui_event_type direction)
{
    const struct target *best = NULL;
    int shortest = INT_MAX;

    for (int i = 0; i < target_count; i++) {
        int distance = distance_towards(from, area_of(&targets[i]), direction);
        if (distance >= 0 && distance < shortest) {
            shortest = distance;
            best = &targets[i];
        }
    }
    return best;
}

/* What is ahead when the screen is left at one side and entered again at the
 * other */
static const struct target *neighbour_wrapped(struct rect from,
                                              enum ui_event_type direction)
{
    switch (direction) {
    case UI_KEY_UP:
        from.y = LCD_HEIGHT * 2;
        break;
    case UI_KEY_DOWN:
        from.y = -LCD_HEIGHT;
        break;
    case UI_KEY_LEFT:
        from.x = LCD_WIDTH * 2;
        break;
    default:
        from.x = -LCD_WIDTH;
        break;
    }
    return neighbour(from, direction);
}

bool ui_focus_can_move(enum ui_event_type direction)
{
    const struct target *focused = find(focused_id);

    return focused && neighbour(area_of(focused), direction);
}

bool ui_move_focus(enum ui_event_type direction, bool wrap)
{
    const struct target *focused = find(focused_id);
    const struct target *next;

    if (!focused)
        return false;
    next = neighbour(area_of(focused), direction);
    if (!next && wrap)
        next = neighbour_wrapped(area_of(focused), direction);
    if (!next || next == focused)
        return false;
    ui_set_focus(next->id);
    return true;
}
