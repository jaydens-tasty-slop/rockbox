/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Calculator: a basic and a scientific keypad, a history, and tools. */
#include "app.h"
#include "token.h"
#include "units.h"
#include "lib/ui/ui_kept_widths.h"
#include "plugintexts/calc_english.h"

/* With few colours: a screen in 6 strips, not 14, as each reads the keys'
 * letters from the card again. The strip is 25 KB of the 128 that a plugin has
 * to itself; 5 strips would leave too little room for the Russian texts. */
UI_STRIP_ROWS(54);

#define STATE_FILE  PLUGIN_DATA_DIR "/calc.dat"

struct state state;

/* ---- the saved state ---- */

static void reset_state(void)
{
    memset(&state, 0, sizeof(state));
    state.version = STATE_VERSION;
    bits_reset(&state.bits);
    state.resistor = (struct resistor){         /* 4.7k, 5 % */
        { BAND_YELLOW, BAND_VIOLET, BAND_RED, BAND_GOLD }, 4
    };
    state.units.from = unit_kinds[0].usual_from;
    state.units.to = unit_kinds[0].usual_to;
    state.units.value = 1;
    /* something to look at the first time */
    state.graph.functions[0][0] = TOKEN_SIN;
    state.graph.functions[0][1] = 'x';
    state.graph.functions[0][2] = ')';
    state.quadratic[0] = 1;
    state.quadratic[1] = -3;
    state.quadratic[2] = 2;
    state.pair[0] = state.pair[1] = state.pair[3] = 1;
    state.pair[4] = -1;
    state.pair[2] = 3;
    state.pair[5] = 1;
    state.resistors[0] = state.resistors[1] = 1000;
    state.led[0] = 5;
    state.led[1] = 2;
    state.led[2] = 20;
    calculator_reset(&state.calculator);
}

static uint32_t state_checksum(void)
{
    return rb->crc_32(&state, sizeof(state), 0xffffffff);
}

/* The state and its checksum: a file that is damaged, short or of another
 * version gives the defaults */
static void load_state(void)
{
    uint32_t checksum = 0;
    int file = rb->open(STATE_FILE, O_RDONLY);
    bool good = file >= 0 &&
        rb->read(file, &state, sizeof(state)) == (ssize_t)sizeof(state) &&
        rb->read(file, &checksum, sizeof(checksum)) ==
            (ssize_t)sizeof(checksum) &&
        checksum == state_checksum() && state.version == STATE_VERSION;

    if (file >= 0)
        rb->close(file);
    if (!good)
        reset_state();
}

static void save_state(enum plugin_status status)
{
    uint32_t checksum = state_checksum();
    int file = rb->open(STATE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);

    (void)status;
    if (file < 0)
        return;
    rb->write(file, &state, sizeof(state));
    rb->write(file, &checksum, sizeof(checksum));
    rb->close(file);
}

/* ---- the menu ---- */

/* The last of the entries clears everything. It returns the one chosen, or a
 * negative number. */
static int open_menu(const char *const *entries, int count)
{
    const struct ui_app_menu menu = {
        .title = ui_tr(CALC_NAME), .entries = entries, .count = count,
#ifdef CALC_PAGES
        .help = ui_tr(CALC_HELP_PAGES),
#else
        .help = ui_tr(CALC_HELP),
#endif
    };

    int chosen = ui_app_menu(&menu);

    if (chosen == count - 1 && ui_confirm(ui_tr(CALC_CLEAR_EVERYTHING_ASK))) {
        int tab = state.tab;
        reset_state();
        state.tab = tab;
    }
    return chosen;
}

#ifdef CALC_PAGES
int open_keys_menu(int first)
{
    static const ui_text_id texts[] = {
        [MENU_HISTORY] = CALC_HISTORY, [MENU_TOOLS] = CALC_TAB_TOOLS,
        /* in the order of the keys' codes */
        [MENU_MEMORY] = CALC_CLEAR_MEMORY, CALC_RECALL_MEMORY,
        CALC_ADD_TO_MEMORY, CALC_SUBTRACT_FROM_MEMORY,
        [MENU_CLEAR] = CALC_CLEAR_EVERYTHING,
    };
    const char *entries[ARRAYLEN(texts)];

    ui_tr_all(entries, texts, ARRAYLEN(texts));
    int chosen = open_menu(entries + first, ARRAYLEN(entries) - first);

    return chosen < 0 ? -1 : first + chosen;
}
#endif

void open_app_menu(void)
{
    const char *const entries[] = { ui_tr(CALC_CLEAR_EVERYTHING) };

    open_menu(entries, ARRAYLEN(entries));
}

enum plugin_status plugin_start(const void *parameter)
{
    static struct ui_app app = {
        .name = "calc", .texts = &calc_texts, .leave = save_state,
    };

    (void)parameter;
    load_state();
    app.first = state.tab == TAB_TOOLS ? &tools_screen : &calculator_screen;
    return ui_run(&app);
}
