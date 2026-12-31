/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An element's card: a page of facts. The next element's comes with a swipe. */
#include "app.h"
#include "large_text.h"

enum { ID_PREVIOUS = 1, ID_NEXT };

#define MAX_FACT_ROWS 28        /* 12 facts, most on two rows in a large font */

/* What the card says about one element */
struct page {
    int number;
    struct ui_list list;
    struct { const char *label; char value[48]; } rows[MAX_FACT_ROWS];
};

/* The one shown, and the one beside it that comes or goes with a swipe */
static struct page pages[2];
static struct page *shown = &pages[0], *beside = &pages[1];
static const struct page *page_in_list;         /* whose rows are drawn */
static struct ui_anim slide;                    /* how far `shown` is off */
static enum { DRAG_NONE, DRAG_SIDEWAYS, DRAG_DOWN } drag;

static void add_line(struct page *page, const char *label, const char *value,
                     int length)
{
    int index = page->list.count;

    if (index == MAX_FACT_ROWS)
        return;
    page->rows[index].label = label;
    rb->snprintf(page->rows[index].value, sizeof(page->rows[index].value),
                 "%.*s", length, value);
    page->list.count++;
}

/* A value too long to stand beside its label goes below it, and one too long
 * for that (electrons, on a small screen) breaks after its first word. NULL:
 * not known. */
static void add_row(struct page *page, const char *label, const char *value)
{
    int width = LCD_WIDTH - 2 * ui_metrics.margin - 3 * ui_metrics.gap - 4;

    if (!value)
        value = ui_tr(PERIODIC_NOT_KNOWN);
    if (ui_text_width(label) + ui_text_width(value) > width) {
        const char *space = rb->strchr(value, ' ');

        add_line(page, label, "", 0);
        label = "";
        if (space && ui_text_width(value) > width) {
            add_line(page, label, value, space - value);
            value = space + 1;
        }
    }
    add_line(page, label, value, rb->strlen(value));
}

static void add_number_row(struct page *page, const char *label, int number)
{
    char text[12];

    rb->snprintf(text, sizeof(text), "%d", number);
    add_row(page, label, text);
}

/* `none`: what to say for "-" */
static void add_fact_row(struct page *page, const char *label, enum fact fact,
                         const char *unit, const char *none)
{
    char value[32], text[40];

    if (!get_fact(page->number, fact, value, sizeof(value)))
        add_row(page, label, NULL);
    else if (rb->strcmp(value, "-") == 0)
        add_row(page, label, none);
    else {
        rb->snprintf(text, sizeof(text), "%s%s",
                     value + (value[0] == 's'), unit);
        ui_number_signs(text);
        add_row(page, label, text);
    }
}

static void add_place_rows(struct page *page)
{
    int group = group_of(page->number);
    const char block[] = { block_of(page->number), '\0' };

    if (group)
        add_number_row(page, ui_tr(PERIODIC_GROUP), group);
    else
        add_row(page, ui_tr(PERIODIC_GROUP), ui_tr(PERIODIC_NO_GROUP));
    add_number_row(page, ui_tr(PERIODIC_PERIOD), period_of(page->number));
    add_row(page, ui_tr(PERIODIC_BLOCK), block);
}

static void add_physical_rows(struct page *page)
{
    static const char degrees[] = " \xc2\xb0""C";
    static const ui_text_id states[] = {
        [STATE_NOT_KNOWN] = PERIODIC_NOT_KNOWN, [SOLID] = PERIODIC_SOLID,
        [LIQUID] = PERIODIC_LIQUID, [GAS] = PERIODIC_GAS,
    };
    enum state state = state_of(page->number);
    bool sublimes = *fact_start(page->number, BOILS) == 's';

    add_row(page, ui_tr(PERIODIC_AT_ROOM_TEMPERATURE), ui_tr(states[state]));
    add_fact_row(page, ui_tr(PERIODIC_MELTS), MELTS, degrees,
                 ui_tr(PERIODIC_NOT_AT_1_ATM));
    add_fact_row(page, ui_tr(sublimes ? PERIODIC_SUBLIMES : PERIODIC_BOILS),
                 BOILS, degrees, NULL);
    add_fact_row(page, ui_tr(PERIODIC_DENSITY), DENSITY,
                 state == GAS ? " g/L" : " g/cm\xc2\xb3", NULL);
}

static void add_discovery_row(struct page *page)
{
    char fact[12], text[40];
    const char *value = get_fact(page->number, DISCOVERED, fact, sizeof(fact));

    if (value && (*value == '~' || *value == '<')) {
        rb->snprintf(text, sizeof(text),
                     ui_tr(*value == '~' ? PERIODIC_ABOUT_YEAR
                                         : PERIODIC_BEFORE_YEAR), value + 1);
        value = text;
    } else if (value && *value == '0')
        value = ui_tr(PERIODIC_ANTIQUITY);
    add_row(page, ui_tr(PERIODIC_DISCOVERED), value);
}

static void fill_page(struct page *page, int number)
{
    const char *other;
    char text[16];

    page->number = number;
    page->list.count = 0;
    add_row(page, ui_tr(PERIODIC_KIND), category_name(category_of(number)));
    add_fact_row(page, ui_tr(PERIODIC_MASS), MASS, "", NULL);
    add_place_rows(page);
    add_physical_rows(page);
    add_fact_row(page, ui_tr(PERIODIC_ELECTRONS), ELECTRONS, "", NULL);
    add_fact_row(page, ui_tr(PERIODIC_ELECTRONEGATIVITY), NEGATIVITY, "",
                 NULL);
    add_discovery_row(page);
    other = also_called(number, text, sizeof(text));
    if (other)
        add_row(page, ui_tr(PERIODIC_ALSO_CALLED), other);
}

/* A screen that is read to be spoken is in English, and drawn again after it.
 * Not filled in each draw(): it measures all rows, and glyphs of a large font
 * come from the card. */
static void fill_in_this_language(struct page *page)
{
    if (page->rows[0].label != ui_tr(PERIODIC_KIND))
        fill_page(page, page->number);
}

static void draw_fact_row(struct rect r, int index, bool focused)
{
    (void)focused;
    ui_text_pair(r, page_in_list->rows[index].label, ui_colors.text_dim,
                 page_in_list->rows[index].value, ui_colors.text);
}

/* The symbol and the number on the colour of their kind */
static void draw_banner(struct rect r, int number)
{
    char text[12];

    ui_fill_round(r, ui_metrics.radius,
                  tint_of(category_of(number)));
    r = rect_inset(r, ui_metrics.gap, ui_metrics.gap);
    get_fact(number, SYMBOL, text, sizeof(text));
    draw_large_text(r, text, ui_colors.text);
    rb->snprintf(text, sizeof(text), "%d", number);
    ui_digits(rect_cut_top(&r, UI_SMALL ? 9 : 14), text, ui_colors.text,
              UI_LEFT);
}

/* `offset`: how far the facts are to the side. The banner goes less far, as
 * it is narrower, so that the next one follows it at once. */
static void draw_page(struct page *page, struct rect banner, struct rect facts,
                      int offset)
{
    int banner_offset = offset * (banner.w + ui_metrics.gap) / LCD_WIDTH;
    struct rect previous = ui_clip(banner);

    draw_banner(rect_offset(banner, banner_offset, 0), page->number);
    ui_clip_restore(previous);
    page_in_list = page;
    ui_list(rect_offset(facts, offset, 0), &page->list);
}

static void card_draw(void)
{
    struct rect area = ui_screen_area(), banner;
    int offset = ui_anim_value(&slide);

    fill_in_this_language(shown);
    ui_header(&area, name_of(shown->number), false);
    ui_key_hint(&area, ui_tr(LANG_BACK), ui_tr(UI_NEXT));
    rect_cut_top(&area, ui_metrics.gap / 2);
    banner = rect_cut_top(&area, UI_SMALL ? 30 : 60);
    rect_cut_top(&area, ui_metrics.gap);
    if (UI_TOUCH) {
        ui_icon_button(rect_cut_left(&banner, ui_metrics.target),
                       UI_ICON_BACK, UI_SECONDARY, ID_PREVIOUS);
        ui_icon_button(rect_cut_right(&banner, ui_metrics.target),
                       UI_ICON_FORWARD, UI_SECONDARY, ID_NEXT);
        banner = rect_inset(banner, ui_metrics.gap, 0);
    }
    draw_page(shown, banner, area, offset);
    if (offset != 0)
        draw_page(beside, banner, area,
                  offset + (offset < 0 ? LCD_WIDTH : -LCD_WIDTH));
    if (ui_anim_running(&slide))
        ui_animate((struct rect){ 0, banner.y, LCD_WIDTH,
                                  rect_bottom(area) - banner.y });
}

/* `page` as far down as the other, or to its end if that is sooner */
static void scroll_like(struct page *page, const struct page *other)
{
    int content = page->list.count * page->list.row_height;
    int farthest = MAX(content - other->list.area.h, 0);

    page->list.area = other->list.area; /* a list that has none starts over */
    ui_anim_start(&page->list.scroll, 0,
                  MIN(ui_anim_value(&other->list.scroll), farthest), 0,
                  UI_EASE_LINEAR);
}

/* The page's tint with steps for the edges of the large letters, and those of
 * the pages beside it */
static void share_page_colors(void)
{
    ui_color tint = tint_of(category_of(current_element));
    const ui_color colors[] = {
        tint,
        tint_of(category_of(neighbour(current_element, 1))),
        tint_of(category_of(neighbour(current_element, -1))),
        ui_mix(tint, ui_colors.text, 50),
        ui_mix(tint, ui_colors.text, 25),
        ui_mix(tint, ui_colors.text, 75),
    };

    ui_use_colors(colors, ARRAYLEN(colors));
}

/* To the element before or after: it slides in, at the same fact */
static void turn_page(int step)
{
    struct page *leaving = shown;
    int offset = ui_anim_value(&slide);

    shown = beside;
    beside = leaving;
    current_element = neighbour(leaving->number, step);
    share_page_colors();
    fill_page(shown, current_element);
    scroll_like(shown, leaving);
    ui_anim_start(&slide, offset + ui_onward(step * LCD_WIDTH), 0, HZ / 4,
                  UI_EASE_OUT);
}

static void drag_page(int offset)
{
    int number = neighbour(shown->number, ui_onward(offset) < 0 ? 1 : -1);

    if (beside->number != number) {
        fill_page(beside, number);
        scroll_like(beside, shown);
    }
    ui_anim_start(&slide, 0, offset, 0, UI_EASE_LINEAR);
}

static void release_page(const struct ui_event *event)
{
    int swiped = ui_swipe(event);

    if (swiped)
        turn_page(ui_onward(swiped));
    else
        ui_anim_retarget(&slide, 0, HZ / 6);
}

/* Sideways turns the page, up and down scrolls it: whichever it starts as */
static bool card_drag(const struct ui_event *event)
{
    int across = event->x - event->start_x, down = event->y - event->start_y;

    if (drag == DRAG_NONE)
        drag = abs(across) > abs(down) ? DRAG_SIDEWAYS : DRAG_DOWN;
    if (drag == DRAG_DOWN)
        return ui_list_event(&shown->list, event);
    drag_page(across);
    return true;
}

static bool card_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_KEY_SELECT:
        ui_pop();
        return true;
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        turn_page(event->type == ui_onward_key() ? 1 : -1);
        return true;
    case UI_ACTIVATE:
        turn_page(event->target == ID_NEXT ? 1 : -1);
        return true;
    case UI_TOUCH_DRAG:
        return card_drag(event);
    case UI_TOUCH_UP:
        if (drag != DRAG_SIDEWAYS)
            return ui_list_event(&shown->list, event);
        release_page(event);
        return true;
    case UI_TOUCH_DOWN:
        drag = DRAG_NONE;
        /* fall through */
    default:
        return ui_list_event(&shown->list, event);
    }
}

static const struct ui_screen card_screen = {
    .name = "card", .enter = share_page_colors, .draw = card_draw,
    .event = card_event,
    .grid = true,                       /* Left turns; held, it goes back */
};

void open_card(int number)
{
    current_element = number;
    for (int i = 0; i < 2; i++)
        pages[i].list = (struct ui_list){
            .row_height = ui_metrics.text + (UI_SMALL ? 2 : 9),
            .draw_row = draw_fact_row,
        };
    fill_page(shown, number);
    beside->number = 0;
    ui_anim_start(&slide, 0, 0, 0, UI_EASE_LINEAR);
    ui_push(&card_screen);
}
