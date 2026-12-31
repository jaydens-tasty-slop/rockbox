/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Resistors: the colour code, both ways on one page; several together; and
 * the one an LED needs. */
#include "app.h"
#include "form.h"
#include "label.h"
#include "maths.h"
#include "number.h"
#include "resistance.h"

/* ---- the colours ---- */

static const struct { ui_text_id name; ui_color color; } band_colors[] = {
    [BAND_BLACK] = { CALC_BLACK, 0x101010 },
    [BAND_BROWN] = { CALC_BROWN, 0x7A4A1E },
    [BAND_RED] = { CALC_RED, 0xD22B2B },
    [BAND_ORANGE] = { CALC_ORANGE, 0xF08A24 },
    [BAND_YELLOW] = { CALC_YELLOW, 0xF4D22E },
    [BAND_GREEN] = { CALC_GREEN, 0x2E9B4F },
    [BAND_BLUE] = { CALC_BLUE, 0x2F63D6 },
    [BAND_VIOLET] = { CALC_VIOLET, 0x8E44C6 },
    [BAND_GREY] = { CALC_GREY, 0x8C8C8C },
    [BAND_WHITE] = { CALC_WHITE, 0xF5F5F5 },
    [BAND_GOLD] = { CALC_GOLD, 0xB8923A },
    [BAND_SILVER] = { CALC_SILVER, 0xC4C8CC },
    [BAND_NONE] = { CALC_NO_BAND, 0xD9C39A },         /* the body's own */
};

#define BODY_COLOR  0xD9C39A
#define LEAD_COLOR  0x9AA0A6

#define CAPTION_TEXT 96

static ui_color text_on(ui_color color)
{
    int brightness = ((color >> 16) & 0xff) * 3 + ((color >> 8) & 0xff) * 6 +
                     (color & 0xff);

    return brightness > 1300 ? 0x101010 : 0xFFFFFF;
}

/* ---- the colour code ---- */

enum { ID_VALUE = ID_OWN, ID_COUNT, ID_BANDS, ID_COLORS = ID_BANDS + MAX_BANDS };

static int current_band;        /* the next colour chosen is for this one */

static void draw_value(struct rect r)
{
    char ohms[NUMBER_TEXT_SIZE], tolerance[NUMBER_TEXT_SIZE], text[72];

    resistance_format(ohms, resistor_ohms(&state.resistor));
    number_format(tolerance, resistor_tolerance(&state.resistor), 4);
    rb->snprintf(text, sizeof(text), "%s" SIGN_OHM "  " SIGN_PLUS_MINUS "%s%%",
                 ohms, tolerance);
    ui_number_signs(text);
    ui_card(r, ID_VALUE);
    ui_say_changes(r);
    label_draw(r, text, ui_colors.text, UI_CENTER);
}

static struct rect band_rect(struct rect body, int band)
{
    int count = state.resistor.count, width = body.w / (2 * count + 2);
    /* the tolerance stands apart from the others */
    int place = 2 * band + 1 + (band == count - 1 ? 1 : 0);

    return (struct rect){ body.x + place * width, body.y, width, body.h };
}

static const char *band_name(int band)
{
    _Static_assert(CALC_DIGIT_3 - CALC_DIGIT_1 == 2, "a digit is missing");
    if (band == state.resistor.count - 1)
        return ui_tr(CALC_TOLERANCE);
    return ui_tr(band == state.resistor.count - 2 ? CALC_TIMES
                                                  : CALC_DIGIT_1 + band);
}

/* "Tolerance: Gold", also the caption under the resistor */
static void describe_band(char *text, int size, int band)
{
    ui_format(text, size, ui_tr(CALC_BAND), band_name(band),
              ui_tr(band_colors[state.resistor.bands[band]].name));
}

static void name_band(int id, int band)
{
    char name[CAPTION_TEXT];

    if (!ui_is_read())
        return;
    describe_band(name, sizeof(name), band);
    ui_name(id, name);
}

static void draw_band(struct rect body, int band)
{
    struct rect r = band_rect(body, band);
    struct rect mark = { r.x, rect_bottom(r) + (UI_SMALL ? 2 : 5), r.w,
                         UI_SMALL ? 2 : 3 };
    int id = ID_BANDS + band;

    ui_target(rect_inset(r, -r.w / 2, 0), id);
    name_band(id, band);
    ui_fill(r, band_colors[state.resistor.bands[band]].color);
    if (band == current_band)
        ui_fill(mark, ui_colors.accent);
    if (ui_is_focused(id))
        ui_outline_round(rect_inset(r, -3, -3), 3, 2, ui_colors.text);
}

static void draw_resistor(struct rect r)
{
    int lead = r.w / 10;
    struct rect body = rect_inset(r, lead, UI_SMALL ? 5 : 9);

    ui_fill((struct rect){ r.x, rect_mid_y(r) - 1, r.w, UI_SMALL ? 2 : 4 },
            LEAD_COLOR);
    ui_fill_round(body, body.h / 3, BODY_COLOR);
    for (int band = 0; band < state.resistor.count; band++)
        draw_band(body, band);
}

/* What the colour means for the current band */
static void color_meaning(enum band_color color, char *text, int size)
{
    static const char *const times[] = {
        "1", "10", "100", "1k", "10k", "100k", "1M", "10M", "100M", "1G",
        "0.1", "0.01"
    };
    struct resistor example = state.resistor;
    char number[NUMBER_TEXT_SIZE];

    if (current_band == state.resistor.count - 1) {
        example.bands[current_band] = color;
        number_format(number, resistor_tolerance(&example), 3);
        rb->snprintf(text, size, "%s%%", number);
    } else if (current_band == state.resistor.count - 2)
        rb->strlcpy(text, times[color], size);
    else
        rb->snprintf(text, size, "%d", color);
    ui_number_signs(text);
}

static void draw_color(struct rect r, enum band_color color)
{
    int id = ID_COLORS + color;
    ui_color surface = band_colors[color].color;
    bool chosen = state.resistor.bands[current_band] == color;
    int radius = ui_metrics.radius * 2 / 3;
    char meaning[NUMBER_TEXT_SIZE];

    ui_target(r, id);
    ui_fill_round(r, radius, ui_is_pressed(id)
                             ? ui_mix(surface, ui_colors.text, 35) : surface);
    ui_outline_round(r, radius, 1, ui_colors.outline);  /* black on black */
    if (ui_is_focused(id) || chosen) {
        ui_outline_round(r, radius, 2, ui_is_focused(id) ? ui_colors.text
                                                         : ui_colors.accent);
        ui_outline_round(rect_inset(r, 2, 2), radius - 2, 1,
                         ui_colors.background);
    }
    color_meaning(color, meaning, sizeof(meaning));
    ui_spoken(rect_row(r, 0, 3, 0), ui_tr(band_colors[color].name));
    ui_text(r, meaning, text_on(surface), UI_CENTER);
}

static void draw_palette(struct rect r)
{
    const int columns = 4, rows = 3;
    int gap = UI_SMALL ? 2 : 6, place = 0;
    bool mirrored = ui_mirror_pause();

    for (int color = 0; color < BAND_COLORS; color++) {
        if (!resistor_allows(&state.resistor, current_band, color))
            continue;
        draw_color(rect_cell(r, place % columns, columns, place / columns,
                             rows, gap), color);
        place++;
    }
    ui_mirror_resume(mirrored);
}

static void colors_draw(void)
{
    struct rect area = ui_screen_area();
    int gap = UI_SMALL ? 3 : ui_metrics.gap;
    int line = ui_metrics.text + (UI_SMALL ? 4 : 14);
    char caption[CAPTION_TEXT], bands[32];

    ui_header(&area, ui_tr(CALC_RESISTOR), false);
    struct rect top = rect_cut_top(&area, line);
    rb->snprintf(bands, sizeof(bands),
                 ui_plural(CALC_BANDS, state.resistor.count),
                 state.resistor.count);
    if (has_large_font() && !ui_is_read())
        rb->snprintf(bands, sizeof(bands), "%d", state.resistor.count);
    ui_button(rect_cut_right(&top, ui_text_width(bands) + 2 * ui_metrics.gap),
              bands, UI_SECONDARY, ID_COUNT);
    rect_cut_right(&top, gap);
    draw_value(top);

    rect_cut_top(&area, gap);
    draw_resistor(rect_cut_top(&area, UI_SMALL ? 34 : 64));
    rect_cut_top(&area, gap / 2);
    describe_band(caption, sizeof(caption), current_band);
    struct rect caption_line = rect_cut_top(&area, ui_metrics.text);
    ui_say_changes(caption_line);       /* on to the next band */
    ui_text(caption_line, caption, ui_colors.text_dim, UI_CENTER);
    rect_cut_top(&area, gap);
    if (!UI_TOUCH)
        rect_cut_bottom(&area, 3);
    draw_palette(area);
}

static void resistance_typed(const char *tokens, double ohms)
{
    (void)tokens;
    if (!resistor_set_ohms(&state.resistor, ohms))
        ui_toast(ui_tr(CALC_NO_BANDS));
}

static void choose_color(enum band_color color)
{
    state.resistor.bands[current_band] = color;
    /* on to the next band, but not round to the first */
    if (current_band < state.resistor.count - 1)
        current_band++;
    /* the colour may not be one of the next band's */
    if (!resistor_allows(&state.resistor, current_band, color))
        ui_set_focus(ID_COLORS + state.resistor.bands[current_band]);
}

static bool colors_event(const struct ui_event *event)
{
    static struct entry_request entry = { .done = resistance_typed };
    int target = event->target;

    if (event->type == UI_KEY_MENU) {
        open_app_menu();
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return false;
    if (target == ID_VALUE) {
        entry.title = ui_tr(CALC_OHMS);
        entry_open(&entry, "");
    } else if (target == ID_COUNT) {
        resistor_set_count(&state.resistor, 9 - state.resistor.count);
        current_band = MIN(current_band, state.resistor.count - 1);
    } else if (target >= ID_BANDS && target < ID_BANDS + MAX_BANDS)
        current_band = target - ID_BANDS;
    else if (target >= ID_COLORS && target < ID_COLORS + BAND_COLORS)
        choose_color(target - ID_COLORS);
    else
        return false;
    return true;
}

static void colors_enter(void)
{
    /* the hardest to tell apart from the others come last */
    static const unsigned char order[] = {
        BAND_RED, BAND_YELLOW, BAND_GREEN, BAND_BLUE, BAND_BROWN, BAND_ORANGE,
        BAND_VIOLET, BAND_GOLD, BAND_NONE, BAND_BLACK, BAND_WHITE, BAND_GREY,
        BAND_SILVER,
    };
    ui_color colors[ARRAYLEN(order) + 1];

    for (unsigned i = 0; i < ARRAYLEN(order); i++)
        colors[i] = band_colors[order[i]].color;
    colors[ARRAYLEN(order)] = LEAD_COLOR;
    ui_use_colors(colors, ARRAYLEN(colors));
    if (ui_focus() == 0) {
        current_band = 0;
        ui_set_focus(ID_COLORS + state.resistor.bands[0]);
    }
}

const struct ui_screen resistor_screen = {
    .name = "resistor", .enter = colors_enter, .draw = colors_draw,
    .event = colors_event, .grid = true,
};

/* ---- several together ---- */

static const struct form_field together_fields[] = {
    { "R1 " SIGN_OHM, &state.resistors[0], NULL, 0 },
    { "R2 " SIGN_OHM, &state.resistors[1], NULL, 0 },
    { "R3 " SIGN_OHM, &state.resistors[2], NULL, 0 },
    { "R4 " SIGN_OHM, &state.resistors[3], NULL, 0 },
};

static void result_in_ohms(struct rect *area, const char *name, double ohms)
{
    char text[NUMBER_TEXT_SIZE + 2];

    resistance_format(text, ohms);
    rb->strlcat(text, SIGN_OHM, sizeof(text));
    ui_number_signs(text);
    form_result(area, name, text);
}

static void together_results(struct rect area)
{
    double in_a_row = 0, conductance = 0;

    for (unsigned i = 0; i < ARRAYLEN(state.resistors); i++)
        if (state.resistors[i] > 0) {
            in_a_row += state.resistors[i];
            conductance += 1 / state.resistors[i];
        }
    if (conductance == 0) {
        form_message(area, ui_tr(CALC_TYPE_RESISTORS));
        return;
    }
    result_in_ohms(&area, ui_tr(CALC_IN_SERIES), in_a_row);
    result_in_ohms(&area, ui_tr(CALC_PARALLEL), 1 / conductance);
}

static const struct form together_form = {
    .title = CALC_SERIES_PARALLEL, .fields = together_fields, .count = 4,
    .columns = 2, .draw_results = together_results,
};

static void together_draw(void)
{
    form_draw(&together_form);
}

static bool together_event(const struct ui_event *event)
{
    return form_event(&together_form, event);
}

const struct ui_screen together_screen = {
    .name = "together", .draw = together_draw, .event = together_event,
};

/* ---- for an LED ---- */

enum { LED_SUPPLY, LED_VOLTS, LED_CURRENT };

static const struct form_field led_fields[] = {
    [LED_SUPPLY] = { NULL, &state.led[LED_SUPPLY], NULL, CALC_SUPPLY_VOLTS },
    [LED_VOLTS] = { NULL, &state.led[LED_VOLTS], NULL, CALC_LED_VOLTS },
    [LED_CURRENT] = { "mA", &state.led[LED_CURRENT], NULL, 0 },
};

/* The smallest usual resistor that takes twice the watts it gets */
static const char *power_rating(double watts)
{
    static const struct { double watts; const char *name; } ratings[] = {
        { 0.125, "1/8 W" }, { 0.25, "1/4 W" }, { 0.5, "1/2 W" },
        { 1, "1 W" }, { 2, "2 W" }, { 3, "3 W" }, { 5, "5 W" },
        { 10, "10 W" }, { 50, "50 W" },
    };

    for (unsigned i = 0; i < ARRAYLEN(ratings); i++)
        if (2 * watts <= ratings[i].watts)
            return ratings[i].name;
    return ui_tr(CALC_OVER_50_W);
}

static void led_results(struct rect area)
{
    double amperes = state.led[LED_CURRENT] / 1000;
    double volts = state.led[LED_SUPPLY] - state.led[LED_VOLTS];

    if (amperes <= 0) {
        form_message(area, ui_tr(CALC_TYPE_CURRENT));
        return;
    }
    if (volts <= 0) {
        form_message(area, ui_tr(CALC_TOO_FEW_VOLTS));
        return;
    }
    double made = resistance_at_least(volts / amperes, 12);
    result_in_ohms(&area, ui_tr(CALC_EXACTLY), volts / amperes);
    result_in_ohms(&area, ui_tr(CALC_USE), made);
    form_result(&area, ui_tr(CALC_RATED), power_rating(volts * volts / made));
}

/* The LED's volts follow from its colour */
static bool led_choose(int field)
{
    static const ui_text_id kinds[] = {
        CALC_LED_INFRARED, CALC_LED_RED, CALC_LED_YELLOW, CALC_LED_GREEN,
        CALC_LED_WHITE, CALC_LED_DEEP_BLUE, CALC_LED_ANOTHER,
    };
    static const double volts[] = { 1.5, 2, 2.1, 2.2, 3.3, 4.6 };

    const char *names[ARRAYLEN(kinds)];

    if (field != LED_VOLTS)
        return false;
    ui_tr_all(names, kinds, ARRAYLEN(kinds));
    int kind = ui_choose(ui_tr(CALC_LED), names, ARRAYLEN(names), -1);
    if (kind == (int)ARRAYLEN(volts))
        return false;
    if (kind >= 0)
        state.led[LED_VOLTS] = volts[kind];
    return true;
}

static const struct form led_form = {
    .title = CALC_LED_RESISTOR, .fields = led_fields, .count = 3, .columns = 2,
    .draw_results = led_results, .choose = led_choose,
};

static void led_draw(void)
{
    form_draw(&led_form);
}

static bool led_event(const struct ui_event *event)
{
    return form_event(&led_form, event);
}

const struct ui_screen led_screen = {
    .name = "led", .draw = led_draw, .event = led_event,
};
