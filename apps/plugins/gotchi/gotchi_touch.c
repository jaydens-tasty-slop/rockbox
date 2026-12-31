/* The Tamagotchi P1 on a touch player: the pet's screen with the toy's three
 * buttons below it. GPL-2.0-or-later, see LICENSE. */
#include "gotchi.h"
#include "lib/ui/ui.h"
#include "lib/ui/ui_mirror.h"
#include "lang.h"
#include "plugintexts/gotchi.h"
#include "plugintexts/gotchi_english.h"

enum { ID_BUTTON = 1, ID_SKIP = ID_BUTTON + 3 };

enum {
    RUN_HZ = 25,
    TAP_TICKS = HZ / 8,         /* the toy misses a shorter press */
    ICON_SCALE = 2,
    BUTTON_SIZE = 56,
};

static enum { NOT_STARTED, NO_ROM, BAD_ROM, CATCHING_UP, RUNNING } state;
static uint32_t behind, caught_up;      /* seconds */
static long last_save;

static int held = -1;                   /* the button under the finger */
static int pressed = -1;                /* the one the toy sees down */
static long pressed_until;

static struct rect panel, buttons;      /* for redrawing only these */

/* ---- drawing ---- */

void gotchi_fill(int x, int y, int w, int h, uint32_t rgb)
{
    ui_fill((struct rect){ x, y, w, h }, rgb);
}

static void draw_panel(struct rect *area)
{
    struct gotchi_layout layout = { .icon = ICON_SCALE };
    struct rect frame;

    layout.dot = LCD_WIDTH / VIEW_COLS;
    layout.h = (VIEW_ROWS + 1) * layout.dot + 24 * ICON_SCALE;
    frame = rect_cut_top(area, layout.h);
    panel = rect_centered(frame, VIEW_COLS * layout.dot, layout.h);
    layout.x = panel.x;
    layout.y = panel.y;
    if (ui_visible(panel))
        gotchi_draw(gotchi_screen(), &layout);
}

static void draw_button(int index)
{
    static const struct { const char *name; ui_text_id action; } button[3] = {
        { "A", GOTCHI_CHOOSE }, { "B", GOTCHI_YES }, { "C", GOTCHI_CANCEL },
    };
    struct rect cell = rect_column(buttons, index, 3, ui_metrics.gap);
    bool down = pressed == index;

    ui_target(cell, ID_BUTTON + index);
    struct rect round = rect_cut_top(&cell, BUTTON_SIZE);
    ui_circle(rect_mid_x(round), rect_mid_y(round), BUTTON_SIZE / 2,
              down ? ui_mix(ui_colors.accent, ui_colors.background, 35)
                   : ui_colors.accent);
    ui_text(round, button[index].name, ui_colors.on_accent, UI_CENTER);
    ui_text(rect_cut_top(&cell, ui_metrics.text + ui_metrics.gap),
            ui_tr(button[index].action), ui_colors.text_dim, UI_CENTER);
}

/* The same in every language, as the toy is */
static void draw_pet(struct rect area)
{
    bool mirrored = ui_mirror_pause();

    draw_panel(&area);
    buttons = rect_centered(area, area.w, BUTTON_SIZE + ui_metrics.gap +
                                          ui_metrics.text);
    for (int i = 0; i < 3; i++)
        draw_button(i);
    ui_mirror_resume(mirrored);
}

static void draw_catching_up(struct rect area)
{
    struct rect block = rect_centered(area, area.w, area.h / 2);
    char text[48], done[12], all[12];

    rb->snprintf(done, sizeof(done), "%lu", (unsigned long)(caught_up / 60));
    rb->snprintf(all, sizeof(all), "%lu", (unsigned long)(behind / 60));
    ui_format(text, sizeof(text), ui_tr(GOTCHI_MINUTES), done, all);
    ui_text(rect_cut_top(&block, ui_metrics.row), ui_tr(GOTCHI_CATCHING_UP),
            ui_colors.text, UI_CENTER);
    ui_progress(rect_cut_top(&block, ui_metrics.gap),
                caught_up * 1000 / behind, ui_colors.accent);
    ui_text(rect_cut_top(&block, ui_metrics.row), text, ui_colors.text_dim,
            UI_CENTER);
    ui_button(rect_cut_top(&block, ui_metrics.button), ui_tr(GOTCHI_SKIP),
              UI_SECONDARY, ID_SKIP);
}

static void pet_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, "Tamagotchi", true);
    switch (state) {
    case NO_ROM:
        ui_message(area, UI_ICON_FILE, ui_tr(GOTCHI_NO_ROM),
                   ui_has_large_font() && !ui_is_read()
                       ? ui_tr(GOTCHI_NO_ROM_SHORT)
                       : ui_tr(GOTCHI_NO_ROM_WHY));
        break;
    case BAD_ROM:
        ui_message(area, UI_ICON_FILE, ui_tr(GOTCHI_BAD_ROM), NULL);
        break;
    case CATCHING_UP:
        draw_catching_up(area);
        break;
    case RUNNING:
        draw_pet(area);
        break;
    default:
        break;
    }
}

/* ---- the buttons ---- */

static void set_pressed(int button)
{
    if (pressed == button)
        return;
    if (pressed >= 0)
        gotchi_press(pressed, false);
    if (button >= 0)
        gotchi_press(button, true);
    pressed = button;
    ui_redraw_rect(buttons);
}

static void press(int button)
{
    set_pressed(button);
    pressed_until = *rb->current_tick + TAP_TICKS;
}

static void let_go_if_due(void)
{
    if (held < 0 && !TIME_BEFORE(*rb->current_tick, pressed_until))
        set_pressed(-1);
}

/* ---- time ---- */

static void run(void)
{
    state = RUNNING;
    held = -1;
    set_pressed(-1);
    gotchi_resume();
    ui_redraw();
}

static void stop(void)
{
    state = BAD_ROM;
    ui_redraw();
}

#ifdef HAVE_KEYLOCK_SCREEN_OFF
/* While the player is locked the pet rests, and then it catches up as when the
 * app opens */
static bool rest(void)
{
    gotchi_quiet();
    return true;
}

static void resumed(long ticks)
{
    if (state != RUNNING)
        return;
    caught_up = 0;
    behind = gotchi_seconds_behind(ticks / HZ);
    if (behind)
        state = CATCHING_UP;
    else
        run();
}
#endif

static void start(void)
{
    caught_up = 0;
    last_save = *rb->current_tick;
    if (!gotchi_load(&behind))
        state = NO_ROM;
    else if (behind)
        state = CATCHING_UP;
    else
        run();
    ui_redraw();
}

/* As much as leaves the screen responsive */
static void catch_up(void)
{
    long until = *rb->current_tick + HZ / 10;

    while (caught_up < behind && TIME_BEFORE(*rb->current_tick, until)) {
        uint32_t seconds = MIN(behind - caught_up, (uint32_t)CATCHUP_CHUNK);

        if (!gotchi_skip_ahead(seconds)) {
            stop();
            return;
        }
        caught_up += seconds;
    }
    if (caught_up == behind)
        run();
    ui_redraw();
}

static void save(void)
{
    if (!gotchi_save())
        ui_toast(ui_tr(GOTCHI_NOT_SAVED));
    last_save = *rb->current_tick;
}

static void pet_tick(void)
{
    if (state == CATCHING_UP)
        catch_up();
    if (state != RUNNING)
        return;
    if (!gotchi_run()) {
        stop();
        return;
    }
    let_go_if_due();
    if (gotchi_changed())
        ui_redraw_rect(panel);
    if (TIME_AFTER(*rb->current_tick, last_save + HZ * AUTOSAVE_SECS))
        save();
}

/* ---- the menu ---- */

static void choose_catch_up(void)
{
    static const ui_text_id ids[CATCHUP_CHOICES] = {
        LANG_OFF, GOTCHI_10_MINUTES, GOTCHI_1_HOUR, GOTCHI_3_HOURS,
        GOTCHI_8_HOURS,
    };
    struct gotchi_settings *settings = gotchi_settings();
    const char *names[CATCHUP_CHOICES];
    int chosen;

    ui_tr_all(names, ids, ARRAYLEN(ids));
    chosen = ui_choose(ui_tr(GOTCHI_LIMIT), names, ARRAYLEN(names),
                       settings->catchup);
    if (chosen >= 0)
        settings->catchup = chosen;
}

/* false: the menu is done */
static bool run_menu(void)
{
    static int selected;
    struct gotchi_settings *settings = gotchi_settings();
    const char *entries[] = {
        ui_tr(state == NOT_STARTED ? GOTCHI_START :
              gotchi_ready() ? GOTCHI_RESUME : GOTCHI_TRY_AGAIN),
        ui_tr(settings->sound ? GOTCHI_SOUND_ON : GOTCHI_SOUND_OFF),
        ui_tr(GOTCHI_LIMIT),
        ui_tr(GOTCHI_NEW_PET),
    };
    const struct ui_app_menu menu = {
        .title = "Tamagotchi", .entries = entries,
        .count = ARRAYLEN(entries), .selected = &selected,
        .help = ui_tr(GOTCHI_HELP), .about = ui_tr(GOTCHI_ABOUT),
    };

    switch (ui_app_menu(&menu)) {
    case 0:
        if (!gotchi_ready())
            start();            /* also to look for the ROM again */
        return false;
    case 1:
        settings->sound = !settings->sound;
        return true;
    case 2:
        choose_catch_up();
        return true;
    case 3:
        if (gotchi_ready() && ui_confirm(ui_tr(GOTCHI_HATCH))) {
            gotchi_new_pet();
            return false;
        }
        return true;
    default:
        if (state == NOT_STARTED)
            ui_quit();          /* back from the start menu */
        return false;
    }
}

static void open_menu(void)
{
    gotchi_quiet();
    while (run_menu())
        ;
    if (state == RUNNING)
        run();                  /* no time has passed for the pet */
}

/* ---- the screen ---- */

static void pet_enter(void)
{
    if (state == NOT_STARTED)
        open_menu();
}

/* A game controller has the toy's buttons on Left, A and Right */
static int controller_button(enum ui_event_type type)
{
    switch (type) {
    case UI_KEY_LEFT:
        return 0;
    case UI_KEY_SELECT:
        return 1;
    case UI_KEY_RIGHT:
        return 2;
    default:
        return -1;
    }
}

static bool pet_event(const struct ui_event *event)
{
    int button = controller_button(event->type);

    if (event->type == UI_KEY_MENU) {
        open_menu();
        return true;
    }
    if (event->type == UI_ACTIVATE && event->target == ID_SKIP) {
        run();
        return true;
    }
    if (state != RUNNING)
        return false;
    if (button >= 0) {
        press(button);
        return true;
    }
    switch (event->type) {
    case UI_TOUCH_DOWN:
        if (event->target >= ID_BUTTON && event->target < ID_BUTTON + 3) {
            held = event->target - ID_BUTTON;
            press(held);
        }
        return false;
    case UI_ACTIVATE_LONG:
        return true;            /* the finger is still down */
    case UI_TOUCH_UP:
    case UI_TOUCH_TAP:
    case UI_ACTIVATE:
    case UI_KEY_BACK:
        held = -1;
        return false;
    default:
        return false;
    }
}

static void leave(enum plugin_status status)
{
    (void)status;
    gotchi_quiet();
    gotchi_save();
}

static const struct ui_screen pet_screen = {
    .name = "pet", .enter = pet_enter, .draw = pet_draw, .event = pet_event,
    .tick = pet_tick, .tick_hz = RUN_HZ, .keep_awake = true,
    UI_PAUSES_LOCKED(rest, resumed)
};

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app gotchi = {
        .name = "gotchi", .first = &pet_screen, .leave = leave,
        .texts = &gotchi_texts,
    };

    (void)parameter;
    return ui_run(&gotchi);
}
