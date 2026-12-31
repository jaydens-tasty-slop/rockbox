/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rockie Talkie: a walkie-talkie between two players */
#define TEXTS_FOR_bttalkie
#include "plugin.h"
#include "../multiplayer/mp_lobby.h"
#include "conversation.h"
#include "test_signal.h"
#include "plugintexts/bluetooth_english.h"

#define TICK_HZ         50
#define FRAME_TICKS     (HZ / 16)       /* the level's rings */
#define LEVEL_FALL      9               /* a frame, of 100 */
#define BAR_TICKS       (HZ / 12)

#if CONFIG_KEYPAD == TS28_PAD || defined(TS17_LARK)
#if CONFIG_KEYPAD == TS28_PAD
#define TALK_KEY        BUTTON_PLAY
#else
#define TALK_KEY        BUTTON_SELECT
#endif
#define TALK_EVENT      UI_KEY_SELECT
#if UI_TOUCH
#define KEY_TEXT(name)  name            /* they speak of the button */
#else
#define KEY_TEXT(name)  name##_SELECT
#endif
#else
/* Not the centre: that is the power key, too, whose circuit resets the player
 * when it is held for 8 to 10 s, whatever runs */
#define TALK_KEY        BUTTON_RIGHT
#define TALK_EVENT      UI_KEY_RIGHT
#define KEY_TEXT(name)  name
#endif

enum { ID_TALK = 1, ID_MODES = 10 };

enum speaker { NOBODY, ME, THEM };

/* The last seconds as bars, the newest at the right: whose and how loud */
enum { BARS = 60 };
static struct { uint8_t speaker, level; } bars[BARS];
static int newest_bar;
static long bar_due;

static bool finger_down;
static int ring_level;                  /* follows the level down slowly */
static long frame_due;
static struct conversation drawn;       /* what the screen shows */

/* Where things are; draw() sets it */
static struct { struct rect button, status, bars; } place;

/* ---- What it says ---- */

static enum speaker who_talks(const struct conversation *state)
{
    return state->sending ? ME : state->hearing ? THEM : NOBODY;
}

/* Whose voice the rings follow: ours is what the button's own colour says */
static enum speaker ring_speaker(const struct conversation *state)
{
    return state->sending && state->hearing ? THEM : who_talks(state);
}

static ui_color speaker_color(enum speaker speaker)
{
    return speaker == ME ? ui_colors.accent
         : speaker == THEM ? ui_colors.positive : ui_colors.outline;
}

static bool in_trouble(const struct conversation *state)
{
    return state->link_away || state->not_getting_through
        || state->breaking_up;
}

static void status_text(char *text, size_t size)
{
    const char *name = mp_other_name();

    if (drawn.link_away)
        rb->strlcpy(text, ui_tr(BT_TALK_LINK_LOST), size);
    else if (drawn.not_getting_through)
        rb->strlcpy(text, ui_tr(BT_TALK_NOT_THROUGH), size);
    else if (drawn.breaking_up)
        rb->snprintf(text, size, ui_tr(BT_TALK_BREAKS_UP), name);
    else if (drawn.sending && drawn.hearing)
        rb->strlcpy(text, ui_tr(BT_TALK_BOTH), size);
    else if (drawn.sending)
        rb->strlcpy(text, ui_tr(BT_TALK_YOU), size);
    else if (drawn.hearing)
        rb->snprintf(text, size, ui_tr(BT_TALK_THEY), name);
    else
        rb->strlcpy(text, ui_tr(drawn.muted ? BT_TALK_MIC_OFF : BT_TALK_READY),
                    size);
}

static int detail_text(void)
{
    static const ui_text_id how[TALK_MODES] = {
        KEY_TEXT(BT_TALK_HOW_PUSH), BT_TALK_HOW_OPEN,
        UI_SMALL ? BT_TALK_HOW_PHONE_SHORT : BT_TALK_HOW_PHONE,
    };

    if (drawn.link_away)
        return BT_RECONNECTING;
    if (drawn.stays_on)
        return BT_TALK_STOP;
    if (drawn.muted)
        return KEY_TEXT(BT_TALK_TURN_ON);
    if (drawn.sending && drawn.mode == TALK_PUSH)
        return BT_TALK_LET_GO;
    return how[drawn.mode];
}

/* ---- Drawing ---- */

static int button_radius(void)
{
    return place.button.w * 36 / 100;
}

static void draw_microphone(struct rect r, bool crossed_out, ui_color color)
{
    static const struct ui_stroke strokes[] = {
        { 50, 22, 50, 46 },                                 /* the body */
        { 26, 44, 30, 58 }, { 30, 58, 41, 67 }, { 41, 67, 59, 67 },
        { 59, 67, 70, 58 }, { 70, 58, 74, 44 },             /* its holder */
        { 50, 67, 50, 84 }, { 36, 84, 64, 84 },             /* the stand */
        { 18, 14, 82, 86 },
    };
    int thin = MAX(r.w / 14, 2);

    ui_strokes(r, strokes, 1, r.w / 4, color);
    ui_strokes(r, strokes + 1, 7, thin, color);
    if (crossed_out)
        ui_strokes(r, strokes + 8, 1, thin, ui_colors.negative);
}

/* As loud as it is, so far do the rings reach out */
static void draw_rings(ui_color color)
{
    int radius = button_radius();
    int reach = (place.button.w / 2 - 1 - radius) * ring_level / 100;
    int x = rect_mid_x(place.button), y = rect_mid_y(place.button);

    if (reach <= 0)
        return;
    ui_circle_alpha(x, y, radius + reach, color, 60);
    ui_circle_alpha(x, y, radius + reach / 2, color, 90);
}

static void draw_talk_button(void)
{
    enum speaker speaker = who_talks(&drawn);
    int radius = button_radius();
    int x = rect_mid_x(place.button), y = rect_mid_y(place.button);
    ui_color color = speaker_color(speaker);

#if UI_TOUCH
    ui_target(place.button, ID_TALK);
#endif
    if (!ui_visible(place.button))
        return;
    draw_rings(speaker_color(ring_speaker(&drawn)));
    ui_circle(x, y, radius, speaker == NOBODY ? ui_colors.surface_high : color);
    if (speaker == NOBODY)
        ui_ring(x, y, radius, MAX(radius / 14, 2),
                drawn.mode == TALK_PUSH || drawn.muted ? ui_colors.outline
                                                       : ui_colors.accent);
    draw_microphone(rect_centered(place.button, radius * 5 / 4, radius * 5 / 4),
                    drawn.muted, speaker == NOBODY ? ui_colors.text
                                                   : ui_colors.on_accent);
}

static void draw_status(void)
{
    char text[112];
    struct rect lines = place.status;

    if (!ui_visible(lines))
        return;
    status_text(text, sizeof(text));
    ui_text(rect_cut_top(&lines, lines.h / 2), text,
            in_trouble(&drawn) ? ui_colors.negative : ui_colors.text,
            UI_CENTER);
    ui_text(lines, ui_tr(detail_text()), ui_colors.text_dim, UI_CENTER);
}

static void draw_bar(struct rect slot, int age)
{
    int index = (newest_bar + BARS - age) % BARS;
    int height = MAX(slot.h * bars[index].level / 100, 2);

    ui_fill(rect_centered(slot, slot.w, height),
            speaker_color(bars[index].speaker));
}

static void draw_bars(void)
{
    int width = UI_SMALL ? 2 : 3;

    if (!ui_visible(place.bars))
        return;
    for (int age = 0; age < BARS; age++)
    {
        int x = rect_right(place.bars) - (age + 1) * (width + 1);
        if (x < place.bars.x)
            break;
        draw_bar((struct rect) { x, place.bars.y, width, place.bars.h }, age);
    }
}

static void draw_modes(struct rect *area)
{
#if UI_TOUCH
    const char *const names[TALK_MODES] = { ui_tr(BT_TALK_PUSH),
                                            ui_tr(BT_TALK_OPEN),
                                            ui_tr(BT_TALK_PHONE) };

    ui_segments(ui_cut_buttons(area), names, TALK_MODES,
                drawn.mode, ID_MODES);
    rect_cut_bottom(area, ui_metrics.gap);
#else
    const char *talk = ui_tr(drawn.mode == TALK_PUSH ? BT_TALK_TALK
                             : drawn.muted ? BT_TALK_UNMUTE : BT_TALK_MUTE);

    bool mirrored = ui_mirror_pause();  /* the keys stay where they are */

    if (TALK_EVENT == UI_KEY_SELECT)
        ui_key_hint(area, talk, ui_tr(BT_MODE));
    else
        ui_key_hint(area, ui_tr(BT_MODE), talk);
    ui_mirror_resume(mirrored);
#endif
}

static void play_draw(void)
{
    struct rect area = ui_screen_area();
    int side;

    ui_header(&area, mp_other_name(), false);
    draw_modes(&area);
    place.bars = rect_cut_bottom(&area, ui_metrics.text * 3 / 2);
    rect_cut_bottom(&area, ui_metrics.gap / 2);
    place.status = rect_cut_bottom(&area, ui_metrics.text * 5 / 2);
    side = MIN(area.w, area.h);
    place.button = rect_centered(area, side, side);
    draw_talk_button();
    draw_status();
    draw_bars();
}

/* ---- What changed ---- */

static int level_of(const struct conversation *state, enum speaker speaker)
{
    switch (speaker)
    {
    case ME:   return state->my_level;
    case THEM: return state->other_level;
    default:   return 0;
    }
}

/* Only while somebody talks: a screen at rest is still */
static void add_bar(const struct conversation *state)
{
    if (who_talks(state) == NOBODY || TIME_BEFORE(ui_now(), bar_due))
        return;
    bar_due = ui_now() + BAR_TICKS;
    newest_bar = (newest_bar + 1) % BARS;
    bars[newest_bar].speaker = who_talks(state);
    bars[newest_bar].level = level_of(state, who_talks(state));
    ui_redraw_rect(place.bars);
}

static void move_rings(const struct conversation *state)
{
    int level = MAX(level_of(state, ring_speaker(state)),
                    ring_level - LEVEL_FALL);

    if (level == ring_level || TIME_BEFORE(ui_now(), frame_due))
        return;
    frame_due = ui_now() + FRAME_TICKS;
    ring_level = who_talks(state) == NOBODY ? 0 : level;
    ui_redraw_rect(place.button);
}

static bool looks_the_same(const struct conversation *state)
{
    return state->sending == drawn.sending && state->hearing == drawn.hearing
        && state->muted == drawn.muted
        && state->stays_on == drawn.stays_on
        && state->link_away == drawn.link_away
        && state->not_getting_through == drawn.not_getting_through
        && state->breaking_up == drawn.breaking_up;
}

static void show_changes(void)
{
    const struct conversation *state = conversation_state();

    if (state->mode != drawn.mode || state->muted != drawn.muted)
        ui_redraw();                    /* the keys' hints, too */
    else if (!looks_the_same(state))
    {
        ui_log("sending %d hearing %d trouble %d %d %d", state->sending,
               state->hearing, state->link_away, state->not_getting_through, state->breaking_up);
        ui_redraw_rect(place.button);
        ui_redraw_rect(place.status);
    }
    drawn = *state;
    add_bar(state);
    move_rings(state);
}

/* ---- Keys and touch ---- */

static long controller_talked;          /* when its A was last held */
static long entered;

static bool key_held(void)
{
    int buttons = rb->button_status();

#ifdef HAVE_PAD_BUTTONS
    if (buttons & BUTTON_PAD_A)
    {
        controller_talked = ui_now();
        return true;
    }
#endif
    return (buttons & TALK_KEY) || finger_down;
}

/* A controller's A talks, too, but comes as Select, just after it is let go
 * or while it is held */
static bool from_controller(void)
{
    return TIME_BEFORE(ui_now(), controller_talked + HZ / 5);
}

static void play_tick(void)
{
    conversation_tick(TALKIE_TEST || key_held());
    test_tick();
    show_changes();
}

/* Not at once: when both start the talk, one's Select may arrive only here */
static void next_mode(void)
{
    if (TIME_BEFORE(ui_now(), entered + HZ))
        return;
    conversation_set_mode((conversation_state()->mode + 1) % TALK_MODES);
}

/* With an open microphone the key or a tap turns it off and on */
static void talk_key_pressed(void)
{
    if (conversation_state()->mode != TALK_PUSH)
        conversation_toggle_mute();
}

static bool play_activate(int target)
{
    finger_down = false;
    if (target == ID_TALK)
        talk_key_pressed();
    else if (target >= ID_MODES && target < ID_MODES + TALK_MODES)
        conversation_set_mode(target - ID_MODES);
    else
        return false;
    return true;
}

static bool play_event(const struct ui_event *event)
{
    switch (event->type)
    {
    case UI_TOUCH_DOWN:
        finger_down = event->target == ID_TALK;
        return true;
    case UI_TOUCH_UP:
    case UI_TOUCH_TAP:
        finger_down = false;
        return true;
    case UI_ACTIVATE:
        return play_activate(event->target);
    case UI_KEY_SELECT:
    case UI_KEY_RIGHT:
        if (event->repeat > 0)
            return true;
        if (event->type == TALK_EVENT || from_controller())
            talk_key_pressed();
        else
            next_mode();
        return true;
    case UI_KEY_SELECT_LONG:            /* a controller's X */
        if (TALK_EVENT == UI_KEY_RIGHT && !from_controller())
            next_mode();
        return true;
    case UI_KEY_UP:
    case UI_KEY_DOWN:
        rb->adjust_volume(event->type == UI_KEY_UP ? 1 : -1);
        return true;
    case UI_KEY_BACK:
    case UI_KEY_LEFT:
    case UI_KEY_MENU:
        finger_down = false;
        mp_ask_to_leave();
        return true;
    default:                    /* held: play_tick() reads the keys */
        return true;
    }
}

/* A finger that talks may slide */
static bool play_owns_drag(int x, int y)
{
    return rect_contains(place.button, x, y);
}

static void play_enter(void)
{
    finger_down = false;
    entered = ui_now();
    controller_talked = entered - HZ;
}

static const struct ui_screen play_screen = {
    .name = "talk", .enter = play_enter, .draw = play_draw,
    .event = play_event, .owns_drag = play_owns_drag, .tick = play_tick,
    .tick_hz = TICK_HZ, .keep_awake = true,
};

static void begin(void)
{
    rb->memset(bars, 0, sizeof(bars));
    ring_level = 0;
    frame_due = bar_due = *rb->current_tick;
    conversation_begin();
    test_begin();
    drawn = *conversation_state();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct mp_game talkie = {
        .id = "talkie", .version = 1, .texts = &bluetooth_texts,
        .title = BT_TALK, .help = KEY_TEXT(BT_TALK_HELP),
        .play = &play_screen, .start = begin, .ended = conversation_end,
        .message = conversation_message,
        .starts_at_once = true, .plays_on = true,
    };

    (void)parameter;
    test_measure_idle();
    return mp_run(&talkie);
}
