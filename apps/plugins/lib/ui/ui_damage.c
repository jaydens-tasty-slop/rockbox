/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The parts of the screen to draw again: a few rectangles that don't
 * overlap. */
#include "ui_internal.h"

static const struct rect whole_screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };

static struct rect parts[UI_MAX_DAMAGE];
static int part_count;
static unsigned times_said;

void ui_damage_reset(void)
{
    part_count = 0;
}

bool ui_damage_pending(void)
{
    return part_count > 0;
}

unsigned ui_damage_times_said(void)
{
    return times_said;
}

void ui_damage_is_all(void)
{
    times_said++;
}

int ui_damage_take(struct rect taken[UI_MAX_DAMAGE])
{
    int count = part_count;

    memcpy(taken, parts, sizeof(parts));
    part_count = 0;
    return count;
}

static void remove_part(int index)
{
    parts[index] = parts[--part_count];
}

/* The part that grows least when r is joined to it */
static int cheapest_to_join(struct rect r)
{
    int cheapest = 0, least = INT_MAX;

    for (int i = 0; i < part_count; i++) {
        struct rect joined = rect_union(parts[i], r);
        int growth = joined.w * joined.h - parts[i].w * parts[i].h;
        if (growth < least) {
            least = growth;
            cheapest = i;
        }
    }
    return cheapest;
}

/* Join r with every part it overlaps; as it grows it may meet more */
static struct rect absorb_overlapping(struct rect r)
{
    int i = 0;

    while (i < part_count) {
        if (rect_overlaps(r, parts[i])) {
            r = rect_union(r, parts[i]);
            remove_part(i);
            i = 0;
        } else
            i++;
    }
    return r;
}

void ui_damage_add(struct rect r)
{
    r = rect_intersection(r, whole_screen);
    if (rect_is_empty(r))
        return;

    r = absorb_overlapping(r);
    if (part_count == UI_MAX_DAMAGE) {
        int joined = cheapest_to_join(r);
        r = rect_union(r, parts[joined]);
        remove_part(joined);
        r = absorb_overlapping(r);
    }
    parts[part_count++] = r;
}

void ui_redraw_rect(struct rect r)
{
    ui_damage_is_all();
    ui_damage_add(r);
}

void ui_redraw(void)
{
    ui_redraw_rect(whole_screen);
}
