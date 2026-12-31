/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "lib/helper.h"
#include "mp_lobby.h"
#include "mp_name.h"
#include "mp_saved.h"

#define POLL_HZ         50
#define DOTS_HZ         3
#define RESULT_AFTER    (HZ * 3 / 2)    /* the last move is seen first */
/* Screens that come up in the middle of play ignore input at first: it was
 * still meant for the game */
#define RESULT_DEAF     (HZ * 3 / 4)
#define PAUSED_DEAF     (HZ * 2)
/* With a link the light stays on this long after the last press or news */
#define AWAKE_FOR       (HZ * 60 * 3)

enum { ID_LOCAL = 1, ID_COMPUTER, ID_CONTINUE, ID_START, ID_LEAVE, ID_AGAIN,
       ID_RECORD, ID_OPTIONS = 10,
       ID_PLAYERS = 100 };

static const struct mp_game *game;
static int link_error;                  /* mp_open()'s, or */
#define LINK_MISSING 1                  /* this player has no link at all */
static bool local;                      /* a match without a link */
static bool against_computer;           /* then with `local` */
static uint32_t match_seed;
static bool in_match;
static bool has_saved;                  /* a match to go on with */
static uint8_t local_options[MP_OPTIONS_MAX];
static long paused_since;

static struct player_link_found players[PLAYER_LINK_FOUND_MAX];
static int player_count;
static char joining[PLAYER_LINK_NAME_MAX];

static struct
{
    int headline, detail;               /* ids of texts */
    char first[PLAYER_LINK_NAME_MAX], second[8];    /* in the detail */
    long shown_at;
} result;
static bool over;               /* the result is known, but not shown yet */
static long result_due;
static bool recording;          /* it is being saved: no button for that yet */

static const struct ui_screen lobby_screen, result_screen, paused_screen;
static void enter_local_room(bool computer);
static void leave_room(void);

/* ---- About the match ---- */

bool mp_is_local(void) { return local; }
bool mp_against_computer(void) { return local && against_computer; }

bool mp_moves_first(void)
{
    bool even = (match_seed & 1) == 0;
    return local || mp_is_host() ? even : !even;
}

int mp_chosen(int index)
{
    int choice = local ? local_options[index] : mp_option(index);
    return choice < game->options[index].count ? choice : 0;
}

static void log_delays(void)
{
    struct mp_delays delays = mp_delays();

    if (!local && delays.count > 0)
        ui_log("round trip %d to %d ms, average %d, of %d", delays.shortest,
               delays.longest, delays.average, delays.count);
}

/* Before the match ends, if it ends without a result */
static void keep_match(void)
{
    struct mp_saved_match match = {
        .version = game->version, .against_computer = against_computer,
        .seed = match_seed,
    };

    if (!in_match || !local || !game->save)
        return;
    rb->memcpy(match.options, local_options, sizeof(match.options));
    has_saved = false;
    if (over)
        mp_saved_forget(game->id);
    else if (!game->save())             /* nothing played: the last one stays */
        has_saved = mp_saved_exists(game->id);
    else                                /* or an older move of it stays */
        has_saved = mp_saved_write(game->id, &match, game->saved,
                                   game->saved_size);
    ui_log("match %s", has_saved ? "kept" : "not kept");
}

static void end_match(void)
{
    if (in_match)
        log_delays();
    if (in_match && game->ended)
        game->ended();
    in_match = over = false;
}

bool mp_is_paused(void) { return !local && mp_state() == MP_RECONNECTING; }

const char *mp_other_name(void) { return local ? "" : mp_opponent(); }

static void show_match(void)
{
    in_match = true;
    mp_delays_restart();
    /* A rematch must not come by the lobby: that would leave this one */
    if (ui_current() == &lobby_screen)
        ui_push(game->play);
    else
        ui_replace(game->play);
}

static void begin_match(void)
{
    over = false;
    ui_log("mp: match with \"%s\", first %d", mp_other_name(),
           mp_moves_first());
    game->start();
    show_match();
}

static void continue_match(void)
{
    struct mp_saved_match match;

    has_saved = false;
    if (mp_saved_read(game->id, &match, game->saved, game->saved_size)
        && match.version == game->version)
    {
        enter_local_room(match.against_computer);
        rb->memcpy(local_options, match.options, sizeof(local_options));
        match_seed = match.seed;
        if (game->restore())
        {
            show_match();
            return;
        }
        leave_room();
    }
    if (mp_saved_is_unread()) {
        rb->splash(HZ * 4, ui_tr(BT_SAVED_UNREAD));
        return;
    }
    mp_saved_forget(game->id);
    rb->splash(HZ, ui_tr(BT_SAVED_BAD));
}

/* A new seed whose lowest bit, who moves first, is not the last one's */
static uint32_t next_seed(void)
{
    uint32_t noise = (uint32_t)*rb->current_tick * 2654435761u;
    return (noise & ~1u) | (~match_seed & 1);
}

static void start_match(void)
{
    match_seed = next_seed();
    if (!local)
        mp_start(match_seed);
    begin_match();
}

/* ---- The lobby ---- */

static struct rect waiting_text;        /* where the dots move, or empty */
static enum mp_state drawn_state;

static void begin_drawing(void)
{
    waiting_text = (struct rect){ 0, 0, 0, 0 };
    drawn_state = mp_state();
}

/* "Looking for players..." with dots that move */
static void draw_waiting(struct rect r, const char *text)
{
    char line[128];
    int width = ui_text_width(text) + ui_text_width("...");
    int dots = ui_is_read() ? 0
               /* else the text would get narrower and wider with them */
               : width > r.w ? 3
               : ui_now() * DOTS_HZ / HZ % 4;

    rb->snprintf(line, sizeof(line), "%s%.*s", text, dots, "...");
    /* placed as if all dots were there, so that the text stands still */
    r = rect_centered(r, MIN(width, r.w), r.h);
    waiting_text = r;
    ui_text(r, line, ui_colors.text_dim, UI_LEFT);
}

/* 0: none */
static int problem_text(void)
{
    if (link_error == PLAYER_LINK_ERR_OFF)
        return BT_IS_OFF;
    if (link_error == PLAYER_LINK_ERR_BUSY)
        return BT_BUSY;
    if (link_error != PLAYER_LINK_OK)
        return BT_UNUSABLE;
    switch (mp_problem())
    {
    case MP_PROBLEM_NO_ANSWER: return BT_NO_ANSWER;
    case MP_PROBLEM_VERSION:   return BT_OTHER_VERSION;
    case MP_PROBLEM_LEFT:      return BT_THEY_LEFT;
    case MP_PROBLEM_LOST:      return BT_WAS_LOST;
    case MP_PROBLEM_NONE:      break;
    }
    return 0;
}

static void draw_player(struct rect r, int index, bool focused)
{
    (void)focused;
    ui_list_row(r, UI_ICON_PLAY, players[index].name, NULL);
}

static struct ui_list player_list = {
    .draw_row = draw_player, .first_id = ID_PLAYERS,
};

/* A button, with fewer words where a large font leaves no room for all */
static void choice_button(struct rect r, int text, enum ui_button_style style,
                          int id)
{
    const char *label = ui_tr(text);
    const char *shorter = ui_tr(id == ID_COMPUTER ? BT_COMPUTER
                                : id == ID_LOCAL ? BT_TWO : text);

    if (ui_text_width(label) > r.w - 2 * 4
        && ui_text_width(shorter) < ui_text_width(label))
        label = shorter;
    ui_button(r, label, style, id);
}

static void draw_local_button(struct rect *area, int label, int id)
{
    if (!label)
        return;
    choice_button(ui_cut_buttons(area), label,
                  UI_SECONDARY, id);
    rect_cut_bottom(area, ui_metrics.gap);
}

/* Of a build without a link: what can be played on this player alone */
static void draw_lobby_without_link(struct rect area)
{
    const char *remark = ui_tr(BT_NO_LINK);
    const struct { int label, id; } buttons[] = {
        { has_saved ? BT_CONTINUE : 0, ID_CONTINUE },
        { game->computer_label, ID_COMPUTER },
        { game->local_label, ID_LOCAL },
    };
    int count = 0, i;

    ui_header(&area, ui_tr(game->title), true);
    ui_key_hint(&area, ui_tr(BT_SELECT), ui_tr(BT_MENU));
    for (i = 0; i < (int)ARRAYLEN(buttons); i++)
        count += buttons[i].label != 0;

    int height = count * (ui_metrics.button + ui_metrics.gap);
    int remark_height = ui_text_wrapped_height(area.w, remark);
    if (height + remark_height <= area.h)
        ui_text_wrapped(rect_cut_bottom(&area, remark_height), remark,
                        ui_colors.text_dim, UI_CENTER);
    area = rect_centered(area, area.w, height - ui_metrics.gap);
    for (i = 0; i < (int)ARRAYLEN(buttons); i++)
    {
        if (!buttons[i].label)
            continue;
        choice_button(rect_cut_top(&area, ui_metrics.button),
                      buttons[i].label, UI_SECONDARY, buttons[i].id);
        rect_cut_top(&area, ui_metrics.gap);
    }
}

static void draw_lobby(struct rect area)
{
    int problem = problem_text();
    char hint[160], looking[64];

    ui_header(&area, ui_tr(game->title), true);
    ui_key_hint(&area, ui_tr(player_count ? BT_PLAY : BT_SELECT),
                ui_tr(BT_MENU));
    draw_local_button(&area, game->local_label, ID_LOCAL);
    draw_local_button(&area, game->computer_label, ID_COMPUTER);
    if (has_saved)
        draw_local_button(&area, BT_CONTINUE, ID_CONTINUE);
    if (problem)
        ui_text(rect_cut_bottom(&area, ui_metrics.text * 3 / 2), ui_tr(problem),
                ui_colors.negative, UI_CENTER);
    if (link_error != PLAYER_LINK_OK)
        return;
    rb->snprintf(looking, sizeof(looking), "%s...", ui_tr(BT_LOOKING));
    draw_waiting(rect_cut_bottom(&area, ui_metrics.text * 3 / 2),
                 ui_tr(ui_text_width(looking) <= area.w ? BT_LOOKING
                                                        : BT_LOOKING_SHORT));
    if (player_count > 0)
    {
        player_list.count = player_count;
        ui_list(area, &player_list);
        return;
    }
    rb->snprintf(hint, sizeof(hint), ui_tr(BT_OPEN_THERE), ui_tr(game->title));
    ui_message(area, UI_ICON_SEARCH, ui_tr(BT_NOBODY), hint);
}

static void draw_joining(struct rect area)
{
    char line[128];

    ui_header(&area, ui_tr(game->title), false);
    ui_button(ui_cut_buttons(&area), ui_tr(BT_CANCEL),
              UI_SECONDARY, ID_LEAVE);
    /* the one who was called has no name yet */
    rb->snprintf(line, sizeof(line), ui_tr(BT_ASKING), joining);
    draw_waiting(area, joining[0] ? line : ui_tr(BT_CONNECTING));
}

/* ---- The room ---- */

static bool is_option_shown(int index)
{
    return mp_against_computer() ? !game->options[index].players_only
                                 : !game->options[index].computer_only;
}

/* With a large font a choice goes under its label if there is room */
static int option_height(int room)
{
    int count = 0, height = ui_metrics.row + ui_metrics.text;

    for (int i = 0; i < game->option_count; i++)
        count += is_option_shown(i);
    return ui_has_large_font() && count * height <= room ? height
                                                         : ui_metrics.row;
}

static void draw_option(struct rect r, int index)
{
    const struct mp_game_option *option = &game->options[index];
    int chosen = mp_chosen(index);
    int text = option->choices ? option->choices[chosen] : 0;
    const char *choice = text ? ui_tr(text) : option->signs[chosen];
    bool mine = local || mp_is_host();
    ui_color color = mine ? ui_colors.accent : ui_colors.text;

    ui_card(r, mine ? ID_OPTIONS + index : 0);
    r = rect_inset(r, ui_metrics.gap, 0);
    if (ui_has_large_font())
    {
        ui_text_pair(r, ui_tr(option->label), ui_colors.text_dim, choice,
                     color);
        return;
    }
    /* apart from each other: a pair could overlap */
    ui_text(rect_cut_right(&r, ui_text_width(choice)), choice, color, UI_RIGHT);
    rect_cut_right(&r, ui_metrics.gap);
    ui_text(r, ui_tr(option->label), ui_colors.text_dim, UI_LEFT);
}

static const char *room_title(void)
{
    if (!local)
        return mp_opponent();
    return ui_tr(against_computer ? game->computer_label : game->local_label);
}

static void draw_room(struct rect area)
{
    bool mine = local || mp_is_host();
    char line[128];

    ui_header(&area, room_title(), false);
    ui_key_hint_if_room(&area, mine ? ui_tr(BT_SELECT) : NULL);
    struct rect bottom = ui_cut_buttons(&area);
    rect_cut_bottom(&area, ui_metrics.gap);
    if (game->starts_at_once && !local)
        draw_waiting(bottom, ui_tr(BT_CONNECTING));
    else if (mine)
        ui_button(bottom, ui_tr(BT_START), UI_PRIMARY, ID_START);
    else
    {
        rb->snprintf(line, sizeof(line), ui_tr(BT_THEY_START), mp_opponent());
        draw_waiting(bottom, line);
    }
    int height = option_height(area.h);
    for (int i = 0; i < game->option_count; i++)
    {
        if (!is_option_shown(i))
            continue;
        draw_option(rect_cut_top(&area, height), i);
        rect_cut_top(&area, ui_metrics.gap);
    }
}

static void lobby_draw(void)
{
    struct rect area = ui_screen_area();

    begin_drawing();
    if (local || mp_state() == MP_ROOM)
        draw_room(area);
    else if (mp_state() == MP_JOINING)
        draw_joining(area);
    else if (link_error == LINK_MISSING)
        draw_lobby_without_link(area);
    else
        draw_lobby(area);
}

/* ---- What happens in both ---- */

static long clock_ms(void)
{
    rb->yield();
    return *rb->current_tick * (1000 / HZ);
}

static void open_link(void)
{
#ifdef HAVE_PLAYER_LINK
    link_error = mp_open(rb->player_link, clock_ms, game->id, game->version,
                         mp_name());
    if (link_error == PLAYER_LINK_OK)
        mp_search(true);
#else
    (void)clock_ms;
    link_error = LINK_MISSING;
#endif
}

static void set_first_options(void)
{
    for (int i = 0; i < game->option_count; i++)
        if (!local)
            mp_set_option(i, game->options[i].initial);
}

static void next_choice(int index)
{
    int choice = (mp_chosen(index) + 1) % game->options[index].count;

    if (local)
        local_options[index] = choice;
    else
        mp_set_option(index, choice);
}

/* Nobody finds this player while it is busy with a match of its own */
static void enter_local_room(bool computer)
{
    mp_close();
    player_count = 0;
    local = true;
    against_computer = computer;
    ui_set_focus(ID_START);
}

static void leave_room(void)
{
    if (local)
    {
        local = false;
        open_link();
    }
    else
        mp_leave();
}

/* The light stays on while another player may turn up or do something, but
 * not all night, and not for a player alone */
static bool awake;
static long awake_since;

static void set_awake(bool on)
{
    awake = on;
    if (on)
        backlight_ignore_timeout();
    else
        backlight_use_settings();
}

static void stay_awake(void)
{
    awake_since = *rb->current_tick;
}

static void waiting_enter(void)
{
    stay_awake();
    set_awake(!local && link_error == PLAYER_LINK_OK);
}

/* Shown, or come back to from the play screen: that match has ended */
static void lobby_enter(void)
{
    if (mp_state() == MP_PLAYING || mp_state() == MP_RECONNECTING)
        mp_leave();
    waiting_enter();
    if (has_saved && ui_focus() == 0)
        ui_set_focus(ID_CONTINUE);
}

static void open_menu(void)
{
    const char *const entries[] = { ui_tr(BT_YOUR_NAME) };
    struct ui_app_menu menu = {
        .title = ui_tr(game->title), .entries = entries,
        .count = link_error == LINK_MISSING ? 0 : ARRAYLEN(entries),
        .help = ui_tr(game->help),
        .help_part = game->help_part ? ui_tr(game->help_part) : "",
        .about = game->about ? ui_tr(game->about) : NULL,
    };

    set_awake(false);                   /* no tick ends it in there */
    bool renamed = ui_app_menu(&menu) == 0 && menu.count > 0
                   && mp_name_edit();
    stay_awake();
    if (!renamed)
        return;
    mp_close();                         /* others find it by the new one */
    open_link();
}

static bool lobby_activate(int id)
{
    int index = id - ID_PLAYERS;

    if (id == ID_CONTINUE)
        continue_match();
    else if (id == ID_LOCAL || id == ID_COMPUTER)
        enter_local_room(id == ID_COMPUTER);
    else if (id == ID_START)
        start_match();
    else if (id == ID_LEAVE)
        leave_room();
    else if (index >= 0 && index < player_count)
    {
        rb->strlcpy(joining, players[index].name, sizeof(joining));
        mp_join(&players[index].address);
    }
    else if (id >= ID_OPTIONS && id < ID_OPTIONS + game->option_count)
        next_choice(id - ID_OPTIONS);
    else
        return false;
    ui_redraw();                /* all of it: setting the focus asks for less */
    return true;
}

static bool lobby_event(const struct ui_event *event)
{
    bool in_lobby = !local && mp_state() <= MP_LOBBY;

    stay_awake();
    if (event->type == UI_ACTIVATE)
        return lobby_activate(event->target);
    if (event->type == UI_KEY_BACK && !in_lobby)
    {
        leave_room();
        ui_redraw();
        return true;
    }
    if (!in_lobby)
        return false;
    if (event->type == UI_KEY_MENU
        || (event->type == ui_onward_key() && ui_metrics.hint > 0))
    {
        open_menu();
        return true;
    }
    return player_count > 0 && ui_list_event(&player_list, event);
}

static void lobby_tick(void)
{
    bool on = !local && link_error == PLAYER_LINK_OK
              && *rb->current_tick - awake_since < AWAKE_FOR;

    if (on != awake)
        set_awake(on);
    if (on)
        rb->reset_poweroff_timer();
    if (mp_state() != drawn_state)      /* called: no event says so */
        ui_redraw();
    else if (!rect_is_empty(waiting_text))
        ui_redraw_rect(waiting_text);
}

static const struct ui_screen lobby_screen = {
    .name = "lobby", .enter = lobby_enter, .draw = lobby_draw,
    .event = lobby_event, .tick = lobby_tick, .tick_hz = DOTS_HZ,
};

/* ---- The link is away for a moment ---- */

static void paused_draw(void)
{
    struct rect area = ui_screen_area();

    begin_drawing();
    ui_header(&area, ui_tr(game->title), false);
    ui_button(ui_cut_buttons(&area), ui_tr(BT_LEAVE),
              UI_SECONDARY, ID_LEAVE);
    draw_waiting(rect_cut_bottom(&area, ui_metrics.text * 2),
                 ui_tr(BT_RECONNECTING));
    ui_message(area, UI_ICON_PAUSE, mp_opponent(), ui_tr(BT_OUT_OF_RANGE));
}

static void back_to_lobby(void)
{
    end_match();
    while (ui_current() != &lobby_screen)
        ui_pop();
    ui_redraw();
}

static bool paused_event(const struct ui_event *event)
{
    if (*rb->current_tick - paused_since < PAUSED_DEAF)
        return true;
    if (event->type != UI_KEY_BACK
        && !(event->type == UI_ACTIVATE && event->target == ID_LEAVE))
        return false;
    mp_leave();
    back_to_lobby();
    return true;
}

static const struct ui_screen paused_screen = {
    .name = "paused", .enter = waiting_enter, .draw = paused_draw,
    .event = paused_event, .tick = lobby_tick, .tick_hz = DOTS_HZ,
};

static void resume(void)
{
    if (ui_current() == &paused_screen)
        ui_pop();
    else
        ui_redraw();
    if (game->resumed)
        game->resumed(*rb->current_tick - paused_since);
}

/* ---- The result ---- */

static void result_draw(void)
{
    struct rect area = ui_screen_area();
    char line[160];

    begin_drawing();
    ui_header(&area, ui_tr(game->title), false);
    ui_key_hint(&area, ui_tr(BT_SELECT), NULL);
    if (local || mp_is_host())
        ui_button_pair(&area,
                       (struct ui_choice){ ui_tr(BT_LEAVE), UI_SECONDARY,
                                           ID_LEAVE },
                       (struct ui_choice){ ui_tr(BT_AGAIN), UI_PRIMARY,
                                           ID_AGAIN });
    else
    {
        struct rect buttons = ui_cut_buttons(&area);
        ui_button(rect_column(buttons, 0, 2, ui_metrics.gap), ui_tr(BT_LEAVE),
                  UI_SECONDARY, ID_LEAVE);
        rb->snprintf(line, sizeof(line), ui_tr(BT_THEY_RESTART), mp_opponent());
        rect_cut_bottom(&area, ui_metrics.gap);
        draw_waiting(rect_cut_bottom(&area, ui_metrics.text * 3 / 2), line);
    }
    if (!recording && game->can_record && game->can_record())
    {
        rect_cut_bottom(&area, ui_metrics.gap);
        ui_button(ui_cut_buttons(&area),
                  ui_tr(BT_SAVE_GAME), UI_SECONDARY, ID_RECORD);
    }
    ui_format(line, sizeof(line), ui_tr(result.detail), result.first,
              result.second);
    ui_message(area, UI_ICON_STAR, ui_tr(result.headline), line);
}

static bool result_event(const struct ui_event *event)
{
    stay_awake();
    if (*rb->current_tick - result.shown_at < RESULT_DEAF)
        return true;
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_AGAIN)
        start_match();
    else if (event->target == ID_RECORD)
    {
        game->record();
        if (!game->can_record())
            ui_set_focus(local || mp_is_host() ? ID_AGAIN : ID_LEAVE);
        ui_redraw();
    }
    else if (event->target == ID_LEAVE)
    {
        leave_room();
        back_to_lobby();
    }
    return true;
}

static const struct ui_screen result_screen = {
    .name = "result", .enter = waiting_enter, .draw = result_draw,
    .event = result_event, .tick = lobby_tick, .tick_hz = DOTS_HZ,
};

static void set_result(int headline, int detail, const char *first,
                       const char *second)
{
    result.headline = headline;
    result.detail = detail;
    rb->strlcpy(result.first, first ? first : "", sizeof(result.first));
    rb->strlcpy(result.second, second ? second : "", sizeof(result.second));
}

static void log_result(void)
{
#if defined(HAVE_DEVLOG) || defined(SIMULATOR)
    char detail[160];

    ui_format(detail, sizeof(detail), ui_tr(result.detail), result.first,
              result.second);
    ui_log("mp: result \"%s\" \"%s\"", ui_tr(result.headline), detail);
#endif
}

static void show_result(void)
{
    log_result();
    result.shown_at = *rb->current_tick;
    if (local && game->save)
    {
        mp_saved_forget(game->id);
        has_saved = false;
    }
    end_match();
    ui_replace(&result_screen);
    ui_set_focus(local || mp_is_host() ? ID_AGAIN : ID_LEAVE);
    ui_say(ui_tr(result.headline));
    if (game->can_record && game->can_record())
    {
        /* a full card is searched for seconds: this page is there by then */
        recording = true;
        ui_draw_now();
        game->record();
        recording = false;
        ui_redraw();
    }
}

void mp_show_result(int headline, int detail, const char *first,
                    const char *second)
{
    set_result(headline, detail, first, second);
    show_result();
}

void mp_show_result_soon(int headline, int detail, const char *first,
                         const char *second)
{
    set_result(headline, detail, first, second);
    result_due = *rb->current_tick + RESULT_AFTER;
    over = true;
}

bool mp_is_over(void)
{
    return over;
}

const char *mp_headline(void)
{
    return ui_tr(result.headline);
}

/* Not over a menu or a question of the game's */
static void show_due_result(void)
{
    if (over && ui_current() == game->play
        && TIME_AFTER(*rb->current_tick, result_due))
        show_result();
}

void mp_ask_to_leave(void)
{
    if (!local)
        mp_away();
    if (!ui_confirm(ui_tr(game->starts_at_once || (local && game->save)
                          ? BT_ASK_LEAVE : BT_ASK_LEAVE_GAME)))
        return;
    keep_match();
    leave_room();
    back_to_lobby();
    if (has_saved)
        ui_set_focus(ID_CONTINUE);
}

/* ---- Records ---- */

void mp_record_names(bool mine_is_first, const char *first_side,
                     const char *second_side, const char **first,
                     const char **second)
{
    const char *other = against_computer ? "Computer" : mp_other_name();

    if (local && !against_computer)
    {
        *first = first_side;
        *second = second_side;
        return;
    }
    *first = mine_is_first ? "Me" : other;
    *second = mine_is_first ? other : "Me";
}

bool mp_tell_recorded(enum mp_record_result result, int words)
{
    ui_toast(ui_tr(result == MP_RECORDED ? words
                   : result == MP_RECORD_NO_ROOM ? BT_CARD_FULL
                   : BT_CARD_FAILED));
    return result == MP_RECORDED;
}

/* ---- The session's events ---- */

/* A new search starts from nothing: those of the last one stay in the list
 * until it has ended */
static void update_players(void)
{
    struct player_link_found found[PLAYER_LINK_FOUND_MAX];
    int count = mp_found(found, PLAYER_LINK_FOUND_MAX);

    if (mp_is_searching() && count < player_count)
        return;
    if (count != player_count)
    {
        ui_log("mp: found %d", count);
        stay_awake();
    }
    if (player_count == 0 && count > 0 && ui_current() == &lobby_screen)
        ui_set_focus(ID_PLAYERS);
    rb->memcpy(players, found, sizeof(players));
    player_count = count;
}

static void take_event(enum mp_event event)
{
    int size;
    const uint8_t *data;

    if (event != MP_EVENT_FOUND)        /* every search ends with one */
        stay_awake();
    switch (event)
    {
    case MP_EVENT_FOUND:
        update_players();
        break;
    case MP_EVENT_JOINED:
        player_count = 0;
        set_first_options();
        ui_set_focus(ID_START);
        if (game->starts_at_once && mp_is_host())
        {
            start_match();
            return;
        }
        break;
    case MP_EVENT_START:
        match_seed = mp_seed();
        begin_match();
        return;
    case MP_EVENT_MESSAGE:
        data = mp_message(&size);
        if (in_match)           /* one that crossed the end changes nothing */
            game->message(data, size);
        return;                 /* the game redraws what it changes */
    case MP_EVENT_PAUSED:
        paused_since = *rb->current_tick;
        if (game->plays_on)
            ui_redraw();
        else
            ui_push(&paused_screen);
        return;
    case MP_EVENT_RESUMED:
        resume();
        return;
    case MP_EVENT_NOT_JOINED:
        joining[0] = '\0';
        break;
    case MP_EVENT_LEFT:
        joining[0] = '\0';
        back_to_lobby();
        break;
    default:
        break;
    }
    ui_redraw();
}

static void log_state(void)
{
#if defined(HAVE_DEVLOG) || defined(SIMULATOR)
    static enum mp_state logged;

    if (mp_state() == logged)
        return;
    logged = mp_state();
    ui_log("mp: state %d, problem %d", logged, mp_problem());
#endif
}

static void poll_session(void)
{
    enum mp_event event;

    log_state();
    show_due_result();
    if (local)
        return;
    while ((event = mp_poll()) != MP_EVENT_NONE)
        take_event(event);
}

#if defined(HAVE_DEVLOG) || defined(SIMULATOR)
void mp_poll_now(void)
{
    poll_session();
}
#endif

static void leave_plugin(enum plugin_status status)
{
    (void)status;
    keep_match();
    end_match();
    mp_close();
}

enum plugin_status mp_run(const struct mp_game *the_game)
{
    static struct ui_app app;

    game = the_game;
    match_seed = *rb->current_tick;
    for (int i = 0; i < game->option_count; i++)
        local_options[i] = game->options[i].initial;
    has_saved = game->save && mp_saved_exists(game->id);
    open_link();
    app = (struct ui_app) {
        .name = game->id, .first = &lobby_screen, .poll = poll_session,
        .poll_hz = POLL_HZ, .leave = leave_plugin,
        .uses_plugin_buffer = game->uses_plugin_buffer,
        .texts = game->texts,
    };
    return ui_run(&app);
}
