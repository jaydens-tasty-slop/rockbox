/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The only screen: the character, what it is doing, and what can be done. */
#include "say_again.h"
#include "groove.h"
#include "mind.h"
#include "saved.h"
#include "speaker.h"
#include "lib/helper.h"

enum { ID_LISTEN = 1, ID_VOICE, ID_KEEP };

#define AWAKE_TICK_HZ   30
#define ASLEEP_TICK_HZ  12

/* ---- layout ---- */

struct layout { struct rect stage, caption, buttons; };

static struct layout lay_out(void)
{
    struct layout layout;
    struct rect area = ui_screen_area();

    rect_cut_top(&area, ui_metrics.header);
    if (!ui_has_few_lines())
        ui_cut_key_hint(&area);
    layout.buttons = UI_TOUCH && HAVE_EAR
                   ? ui_cut_buttons(&area)
                   : (struct rect){ 0, 0, 0, 0 };
    if (UI_TOUCH)
        rect_cut_bottom(&area, ui_metrics.gap);
    layout.caption = rect_cut_bottom(&area, ui_metrics.text + 2);
    layout.stage = area;
    return layout;
}

/* ---- the caption, read once for each frame ---- */

static struct caption {
    int text;                   /* its id */
    bool ear;                   /* it can hear you: with a meter */
    int bars;                   /* of the meter */
} caption;

#define METER_BARS 5

static int speaking_caption(void)
{
    static const ui_text_id says[VOICES] = {
        [VOICE_SQUEAKY] = SAY_AGAIN_SQUEAKS, [VOICE_GIANT] = SAY_AGAIN_BOOMS,
        [VOICE_ROBOT] = SAY_AGAIN_COMPUTES,
        [VOICE_WOBBLY] = SAY_AGAIN_WOBBLES,
        [VOICE_REVERSE] = SAY_AGAIN_BACKWARDS,
        [VOICE_CAVE] = SAY_AGAIN_CALLS, [VOICE_TRIO] = SAY_AGAIN_IN_THREE,
    };

#if HAVE_EAR
    return says[talk_voice()];
#else
    return says[VOICE_SQUEAKY];
#endif
}

static int quiet_caption(void)
{
    if (music_is_playing())
        return SAY_AGAIN_LIKES_MUSIC;
    return mind_mood(*rb->current_tick) == MOOD_BORED ? SAY_AGAIN_BORED
                                                      : SAY_AGAIN_ALL_YOURS;
}

static struct caption read_caption(void)
{
    struct caption now = { 0, false, 0 };

    if (mind_mood(*rb->current_tick) == MOOD_ASLEEP)
        now.text = SAY_AGAIN_ASLEEP;
    else switch (talk_state()) {
    case TALK_WAITING:
        now.text = SAY_AGAIN_SAY_SOMETHING;
        now.ear = true;
        break;
    case TALK_HEARING:
        now.text = SAY_AGAIN_OBBO_LISTENS;
        now.ear = true;
        break;
    case TALK_SPEAKING:
        now.text = speaking_caption();
        break;
    case TALK_KEEPING:
        now.text = SAY_AGAIN_SAVING;
        break;
    default:
        now.text = quiet_caption();
        break;
    }
    if (now.ear)
        now.bars = (talk_heard_loudness() * METER_BARS + 50) / 100;
    return now;
}

/* An ear, and how much goes into it */
static void draw_meter(struct rect r)
{
    static const struct ui_stroke ear[] = {
        { 25, 45, 30, 22 }, { 30, 22, 52, 12 }, { 52, 12, 74, 24 },
        { 74, 24, 78, 46 }, { 78, 46, 58, 68 }, { 58, 68, 50, 86 },
        { 50, 86, 34, 86 }, { 44, 44, 56, 34 }, { 56, 34, 58, 48 },
    };
    ui_color color = ui_colors.positive;

    ui_strokes(rect_cut_left(&r, r.h), ear, ARRAYLEN(ear), UI_SMALL ? 1 : 2,
               color);
    if (r.w < METER_BARS)
        return;
    for (int i = 0; i < METER_BARS; i++) {
        struct rect bar = rect_column(r, i, METER_BARS, UI_SMALL ? 1 : 2);
        int height = bar.h * (i + 3) / (METER_BARS + 5);

        bar.y = rect_mid_y(bar) - height / 2;
        bar.h = height;
        ui_fill(bar, i < caption.bars ? color : ui_colors.outline);
    }
}

static void draw_caption(struct rect r)
{
    const char *words = ui_tr(caption.text);
    int meter = caption.ear ? r.h * 5 / 2 : 0;
    int gap = caption.ear ? ui_metrics.gap : 0;
    int text = ui_text_width(words) + 1;

    if (caption.ear && meter + gap + text > r.w)
        meter = r.h;                    /* only the ear, not how loud it is */
    int width = MIN(meter + gap + text, r.w);

    r = rect_centered(r, width, r.h);
    if (caption.ear)
        draw_meter(rect_cut_left(&r, meter));
    rect_cut_left(&r, gap);
    ui_text(r, words, ui_colors.text, UI_LEFT);
}

/* ---- what can be done ---- */

/* The least width of a button with that label */
static int label_width(const char *label)
{
    return ui_text_width(label) + 2 * 4;
}

static int widest_label(const ui_text_id *labels, int count)
{
    int widest = 0;

    for (int i = 0; i < count; i++)
        widest = MAX(widest, label_width(ui_tr(labels[i])));
    return widest;
}

static void draw_keep_button(struct rect r)
{
    if (talk_has_phrase())
        ui_button(r, ui_tr(SAY_AGAIN_KEEP), UI_SECONDARY, ID_KEEP);
    else
        ui_text(r, ui_tr(SAY_AGAIN_KEEP), ui_colors.outline, UI_CENTER);
}

static void draw_buttons(struct rect r)
{
    static const ui_text_id short_names[VOICES] = {
        [VOICE_SQUEAKY] = SAY_AGAIN_SQUEAK, [VOICE_GIANT] = SAY_AGAIN_GIANT,
        [VOICE_ROBOT] = SAY_AGAIN_ROBOT, [VOICE_WOBBLY] = SAY_AGAIN_WOBBLY,
        [VOICE_REVERSE] = SAY_AGAIN_REWIND, [VOICE_CAVE] = SAY_AGAIN_CAVE,
        [VOICE_TRIO] = SAY_AGAIN_TRIO, [VOICE_MIXED] = SAY_AGAIN_MIXED,
    };

    if (!app_is_listening()) {
        ui_button(r, ui_tr(SAY_AGAIN_LISTEN_TO_ME), UI_PRIMARY, ID_LISTEN);
        return;
    }

    /* Each gets what its label needs, and a share of what is left. There is
     * room for any voice, so that no button moves when it changes. */
    const ui_text_id *names = voice_names;
    int keep_width = label_width(ui_tr(SAY_AGAIN_KEEP));
    int quiet_width = label_width(ui_tr(SAY_AGAIN_QUIET));
    int room = r.w - 2 * ui_metrics.gap - keep_width - quiet_width;

    if (widest_label(names, VOICES) > room)
        names = short_names;
    int spare = (room - widest_label(names, VOICES)) / 3;
    bool keep_fits = spare >= 0;        /* if not, the menu has it */
    spare = MAX(spare, 0);

    ui_button(rect_cut_right(&r, quiet_width + spare), ui_tr(SAY_AGAIN_QUIET),
              UI_SECONDARY, ID_LISTEN);
    rect_cut_right(&r, ui_metrics.gap);
    if (keep_fits) {
        draw_keep_button(rect_cut_right(&r, keep_width + spare));
        rect_cut_right(&r, ui_metrics.gap);
    }
    ui_button(r, ui_tr(names[saved.voice]), UI_PRIMARY, ID_VOICE);
}

/* Each key does something to it, and says so in the bottom row */
static void draw_key_hints(void)
{
    static const struct { enum ui_icon icon; ui_text_id what; } hints[] = {
        { UI_ICON_UP, SAY_AGAIN_PAT }, { UI_ICON_NONE, SAY_AGAIN_TICKLE },
        { UI_ICON_DOWN, SAY_AGAIN_FEET },
    };
    struct rect strip = { 0, LCD_HEIGHT - ui_metrics.hint, LCD_WIDTH,
                          ui_metrics.hint };
    int mark = MAX(ui_metrics.text * 2 / 3, 7), words = 0;

    if (!ui_visible(strip))
        return;
    ui_fill(strip, ui_colors.surface);
    for (int i = 0; i < (int)ARRAYLEN(hints); i++)
        words += mark + 2 + ui_text_width(ui_tr(hints[i].what));
    strip = rect_inset(strip, ui_metrics.margin, 0);
    int gap = MAX((strip.w - words) / ((int)ARRAYLEN(hints) - 1), 2);

    for (int i = 0; i < (int)ARRAYLEN(hints); i++) {
        struct rect key = rect_cut_left(&strip, mark);
        const char *what = ui_tr(hints[i].what);

        if (hints[i].icon == UI_ICON_NONE)
            ui_circle(rect_mid_x(key), rect_mid_y(key), mark / 2 - 1,
                      ui_colors.accent);
        else
            ui_icon(key, hints[i].icon, ui_colors.accent);
        rect_cut_left(&strip, 2);
        ui_text(strip, what, ui_colors.text, UI_LEFT);
        rect_cut_left(&strip, ui_text_width(what) + gap);
    }
}

static const char *right_key_label(void)
{
    return ui_tr(app_is_listening() ? voice_names[saved.voice]
                                    : SAY_AGAIN_LISTEN);
}

/* What Right does is beside the title, at the right; in Arabic and Hebrew what
 * Left does, at the left */
static void draw_right_key(struct rect bar)
{
    const char *what = right_key_label();

    ui_icon(rect_cut_right(&bar, ui_metrics.icon - 2), UI_ICON_FORWARD,
            ui_colors.accent);
    rect_cut_right(&bar, 1);
    ui_text(bar, what, ui_colors.text_dim, UI_RIGHT);
}

/* ---- the screen ---- */

static void play_draw(void)
{
    struct layout layout = lay_out();
    struct rect area = ui_screen_area(), bar = area;

    if (HAVE_EAR && ui_has_few_lines()) {
        /* the title and what Right does share the bar */
        struct rect title = area;
        rect_cut_right(&title, MIN(ui_text_least_width(right_key_label()) +
                                   ui_metrics.icon, area.w / 2));
        ui_header(&title, "Obbo", true);
        rect_cut_top(&area, title.y - area.y);
        rect_cut_left(&bar, title.w);
    } else
        ui_header(&area, UI_SMALL ? "Obbo" : ui_tr(SAY_AGAIN_NAME), true);
    if (ui_visible(layout.caption))
        draw_caption(layout.caption);
    if (HAVE_EAR && UI_TOUCH)
        draw_buttons(layout.buttons);
    if (!UI_TOUCH) {
        if (!ui_has_few_lines())        /* the help says them too */
            draw_key_hints();
        if (HAVE_EAR)
            draw_right_key(rect_cut_top(&bar, ui_metrics.header));
    }
    if (ui_visible(layout.stage)) {
        stage_draw(layout.stage);
        obbo_draw();
        stage_draw_effects();
    }
}

/* What moved since the last frame, and no more */
static void redraw_character(void)
{
    static struct rect before;
    struct rect now = obbo_bounds(), effects = stage_effects_bounds();

    if (!rect_is_empty(effects))
        now = rect_union(now, effects);
    ui_redraw_rect(rect_is_empty(before) ? now : rect_union(now, before));
    before = now;
}

static void redraw_words(void)
{
    static enum talk_state state_before;
    struct caption before = caption;

    caption = read_caption();
    if (talk_state() != state_before)
        ui_redraw();                    /* the buttons too */
    else if (caption.text != before.text || caption.bars != before.bars)
        ui_redraw_rect(lay_out().caption);
    state_before = talk_state();
}

/* ---- going on ---- */

static enum attention attention_now(void)
{
    switch (talk_state()) {
    case TALK_WAITING:
        return ATTENTION_WAITING;
    case TALK_HEARING:
        return ATTENTION_HEARING;
    case TALK_SPEAKING:
        return ATTENTION_SPEAKING;
    default:
        return music_is_playing() ? ATTENTION_DANCING : ATTENTION_FREE;
    }
}

/* Of what it says or hears */
static int loudness_now(void)
{
    return talk_state() == TALK_SPEAKING ? speaker_loudness()
                                         : talk_heard_loudness();
}

/* Asleep it moves little, and the player may switch its light off */
static void settle_down(bool asleep)
{
    static bool was_asleep;

    if (asleep == was_asleep)
        return;
    was_asleep = asleep;
    ui_log(asleep ? "asleep" : "awake");
    ui_set_tick_rate(asleep ? ASLEEP_TICK_HZ : AWAKE_TICK_HZ);
    if (asleep)
        backlight_use_settings();
    else
        backlight_ignore_timeout();
}

static void play_tick(void)
{
    static long last_tick;
    long now = *rb->current_tick;

    app_tick();
    mind_attend(attention_now(), now);
    if (music_is_playing() && groove_step(now))
        mind_beat(now);
    talk_make_noise(mind_tick(loudness_now(), now));
    pose_advance((now - last_tick) * (1000 / HZ));
    last_tick = now;

    bool asleep = mind_mood(now) == MOOD_ASLEEP;
    settle_down(asleep);
    if (!asleep)
        rb->reset_poweroff_timer();
    stage_set_effects(asleep, attention_now() == ATTENTION_DANCING);
    obbo_place();
    redraw_character();
    redraw_words();
}

static void play_enter(void)
{
    stage_set_camera(lay_out().stage);
    obbo_tell_colors();
    caption = read_caption();
    talk_make_noise(mind_tick(0, *rb->current_tick));
    obbo_place();
    backlight_ignore_timeout();
}

/* ---- events ---- */

static bool nothing_to_redraw(void)
{
    ui_redraw_rect((struct rect){ 0, 0, 0, 0 });    /* tick() does it */
    return true;
}

static bool pat(enum obbo_part part, int repeat)
{
    if (repeat == 0)
        mind_touch(part, rb->rand() & 1, *rb->current_tick);
    return nothing_to_redraw();
}

static bool right_key(int repeat)
{
    if (!HAVE_EAR || repeat > 0)
        return nothing_to_redraw();
#if HAVE_EAR
    if (app_is_listening())
        app_set_voice((saved.voice + 1) % VOICES);
    else
        app_listen();
#endif
    return true;
}

/* Its eyes follow the finger */
static void look_at_finger(const struct ui_event *event)
{
    struct rect stage = lay_out().stage;
    int right = (event->x - rect_mid_x(stage)) * 200 / stage.w;
    int up = (rect_mid_y(stage) - event->y) * 200 / stage.h;

    mind_look_at(ui_clamp(right, -100, 100), ui_clamp(up, -100, 100),
                 *rb->current_tick);
}

static bool touch(const struct ui_event *event)
{
    static int from_x, from_y;          /* where it was last felt */
    int stroke = lay_out().stage.w / 4;
    bool lands = event->type == UI_TOUCH_DOWN;

    if (!rect_contains(lay_out().stage, event->x, event->y))
        return false;
    look_at_finger(event);
    if (lands || abs(event->x - from_x) + abs(event->y - from_y) > stroke) {
        from_x = event->x;
        from_y = event->y;
        mind_touch(obbo_part_at(event->x, event->y),
                   event->x > rect_mid_x(lay_out().stage),
                   *rb->current_tick);
    }
    return nothing_to_redraw();
}

static bool activate(int target)
{
#if HAVE_EAR
    switch (target) {
    case ID_LISTEN:
        if (app_is_listening())
            app_be_quiet();
        else
            app_listen();
        return true;
    case ID_VOICE:
        return right_key(0);
    case ID_KEEP:
        app_keep_phrase();
        return true;
    }
#else
    (void)target;
#endif
    return false;
}

static bool play_event(const struct ui_event *event)
{
    if (event->type == ui_onward_key())
        return right_key(event->repeat);
    switch (event->type) {
    case UI_KEY_UP:
        return pat(OBBO_HEAD, event->repeat);
    case UI_KEY_SELECT:
        return pat(OBBO_BELLY, 0);
    case UI_KEY_DOWN:
        return pat(OBBO_FEET, event->repeat);
    case UI_KEY_MENU:
        app_open_menu();
        return true;
    case UI_ACTIVATE:
        return activate(event->target);
    case UI_TOUCH_DOWN:
    case UI_TOUCH_DRAG:
        return touch(event);
    default:
        return false;
    }
}

const struct ui_screen play_screen = {
    .name = "play", .enter = play_enter, .draw = play_draw,
    .event = play_event, .tick = play_tick, .tick_hz = AWAKE_TICK_HZ,
};
