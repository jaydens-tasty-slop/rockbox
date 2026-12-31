/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "display.h"
#include "keys.h"
#include "label.h"

#ifdef CALC_PAGES
/* All that a usual sum needs, on keys that are large enough for a finger. The
 * rest is on the other page, and the memory in the menu. */
#define BASIC_COLUMNS 5
static const struct key basic_keys[] = {
    { '7', ROLE_DIGIT }, { '8', ROLE_DIGIT }, { '9', ROLE_DIGIT },
    { KEY_BACKSPACE, ROLE_FUNCTION }, { KEY_CLEAR, ROLE_CLEAR },

    { '4', ROLE_DIGIT }, { '5', ROLE_DIGIT }, { '6', ROLE_DIGIT },
    { '*', ROLE_OPERATOR }, { '/', ROLE_OPERATOR },

    { '1', ROLE_DIGIT }, { '2', ROLE_DIGIT }, { '3', ROLE_DIGIT },
    { '+', ROLE_OPERATOR }, { '-', ROLE_OPERATOR },

    { KEY_PAGE, ROLE_FUNCTION }, { '0', ROLE_DIGIT }, { '.', ROLE_DIGIT },
    { '%', ROLE_FUNCTION }, { KEY_EQUALS, ROLE_EQUALS },
};
#else
#define BASIC_COLUMNS 4
static const struct key basic_keys[] = {
    { KEY_MEMORY_CLEAR, ROLE_MEMORY }, { KEY_MEMORY_RECALL, ROLE_MEMORY },
    { KEY_MEMORY_ADD, ROLE_MEMORY }, { KEY_MEMORY_SUBTRACT, ROLE_MEMORY },

    { KEY_CLEAR, ROLE_CLEAR }, { KEY_BACKSPACE, ROLE_FUNCTION },
    { '%', ROLE_FUNCTION }, { '/', ROLE_OPERATOR },

    { '7', ROLE_DIGIT }, { '8', ROLE_DIGIT }, { '9', ROLE_DIGIT },
    { '*', ROLE_OPERATOR },

    { '4', ROLE_DIGIT }, { '5', ROLE_DIGIT }, { '6', ROLE_DIGIT },
    { '-', ROLE_OPERATOR },

    { '1', ROLE_DIGIT }, { '2', ROLE_DIGIT }, { '3', ROLE_DIGIT },
    { '+', ROLE_OPERATOR },

    { KEY_SIGN, ROLE_DIGIT }, { '0', ROLE_DIGIT }, { '.', ROLE_DIGIT },
    { KEY_EQUALS, ROLE_EQUALS },
};
#endif

#if defined(CALC_PAGES)
#define SCIENTIFIC_COLUMNS 5
static const struct key scientific_keys[] = {
    { KEY_SECOND, ROLE_FUNCTION }, { KEY_VARIABLES, ROLE_FUNCTION },
    { KEY_ANGLE, ROLE_FUNCTION }, { '(', ROLE_FUNCTION },
    { ')', ROLE_FUNCTION },

    { TOKEN_SIN, ROLE_FUNCTION }, { TOKEN_COS, ROLE_FUNCTION },
    { TOKEN_TAN, ROLE_FUNCTION }, { TOKEN_LN, ROLE_FUNCTION },
    { TOKEN_LOG, ROLE_FUNCTION },

    { TOKEN_SQUARED, ROLE_FUNCTION }, { '^', ROLE_FUNCTION },
    { TOKEN_SQUARE_ROOT, ROLE_FUNCTION }, { '!', ROLE_FUNCTION },
    { TOKEN_PI, ROLE_FUNCTION },

    { KEY_PAGE, ROLE_DIGIT }, { KEY_SIGN, ROLE_FUNCTION },
    { TOKEN_EXPONENT, ROLE_FUNCTION }, { TOKEN_ANSWER, ROLE_FUNCTION },
    { KEY_MENU, ROLE_DIGIT },
};
#elif UI_SMALL
/* Five wide: "asin" has to fit */
#define SCIENTIFIC_COLUMNS 5
static const struct key scientific_keys[] = {
    { KEY_SECOND, ROLE_FUNCTION }, { KEY_VARIABLES, ROLE_FUNCTION },
    { KEY_ANGLE, ROLE_FUNCTION }, { '(', ROLE_FUNCTION },
    { ')', ROLE_FUNCTION },

    { TOKEN_SIN, ROLE_FUNCTION }, { TOKEN_COS, ROLE_FUNCTION },
    { TOKEN_TAN, ROLE_FUNCTION }, { TOKEN_LN, ROLE_FUNCTION },
    { TOKEN_LOG, ROLE_FUNCTION },

    { TOKEN_SQUARED, ROLE_FUNCTION }, { '^', ROLE_FUNCTION },
    { TOKEN_SQUARE_ROOT, ROLE_FUNCTION }, { '!', ROLE_FUNCTION },
    { TOKEN_PI, ROLE_FUNCTION },

    { '7', ROLE_DIGIT }, { '8', ROLE_DIGIT }, { '9', ROLE_DIGIT },
    { KEY_BACKSPACE, ROLE_FUNCTION }, { KEY_CLEAR, ROLE_CLEAR },

    { '4', ROLE_DIGIT }, { '5', ROLE_DIGIT }, { '6', ROLE_DIGIT },
    { '*', ROLE_OPERATOR }, { '/', ROLE_OPERATOR },

    { '1', ROLE_DIGIT }, { '2', ROLE_DIGIT }, { '3', ROLE_DIGIT },
    { '+', ROLE_OPERATOR }, { '-', ROLE_OPERATOR },

    { '0', ROLE_DIGIT }, { '.', ROLE_DIGIT },
    { TOKEN_EXPONENT, ROLE_DIGIT }, { TOKEN_ANSWER, ROLE_FUNCTION },
    { KEY_EQUALS, ROLE_EQUALS },
};
#else
/* Six wide: nearly square keys, for fingers */
#define SCIENTIFIC_COLUMNS 6
static const struct key scientific_keys[] = {
    { KEY_SECOND, ROLE_FUNCTION }, { TOKEN_SIN, ROLE_FUNCTION },
    { TOKEN_COS, ROLE_FUNCTION }, { TOKEN_TAN, ROLE_FUNCTION },
    { TOKEN_LN, ROLE_FUNCTION }, { TOKEN_LOG, ROLE_FUNCTION },

    { KEY_VARIABLES, ROLE_FUNCTION }, { TOKEN_SQUARED, ROLE_FUNCTION },
    { '^', ROLE_FUNCTION }, { TOKEN_SQUARE_ROOT, ROLE_FUNCTION },
    { '!', ROLE_FUNCTION }, { TOKEN_PI, ROLE_FUNCTION },

    { KEY_ANGLE, ROLE_FUNCTION }, { '7', ROLE_DIGIT }, { '8', ROLE_DIGIT },
    { '9', ROLE_DIGIT }, { KEY_BACKSPACE, ROLE_FUNCTION },
    { KEY_CLEAR, ROLE_CLEAR },

    { '(', ROLE_FUNCTION }, { '4', ROLE_DIGIT }, { '5', ROLE_DIGIT },
    { '6', ROLE_DIGIT }, { '*', ROLE_OPERATOR }, { '/', ROLE_OPERATOR },

    { ')', ROLE_FUNCTION }, { '1', ROLE_DIGIT }, { '2', ROLE_DIGIT },
    { '3', ROLE_DIGIT }, { '+', ROLE_OPERATOR }, { '-', ROLE_OPERATOR },

    { TOKEN_ANSWER, ROLE_FUNCTION }, { '0', ROLE_DIGIT }, { '.', ROLE_DIGIT },
    { TOKEN_EXPONENT, ROLE_DIGIT }, { '%', ROLE_FUNCTION },
    { KEY_EQUALS, ROLE_EQUALS },
};
#endif

static enum keys_layer layer;
static enum keys_use use;
static bool on_second_page;             /* CALC_PAGES */

static const struct { unsigned char main, second, variables; } layers[] = {
    { TOKEN_SIN, TOKEN_ASIN, 'x' },
    { TOKEN_COS, TOKEN_ACOS, 'A' },
    { TOKEN_TAN, TOKEN_ATAN, 'B' },
    { TOKEN_LN, KEY_E_POWER, 'C' },
    { TOKEN_LOG, KEY_TEN_POWER, 'D' },
    { TOKEN_SQUARED, TOKEN_CUBED, TOKEN_STORE },
    { '^', TOKEN_ROOT, TOKEN_ABS },
    { TOKEN_SQUARE_ROOT, TOKEN_CUBE_ROOT, TOKEN_MODULO },
    { '!', TOKEN_RECIPROCAL, TOKEN_COMBINATIONS },
    { TOKEN_PI, TOKEN_EULER, TOKEN_PERMUTATIONS },
#if UI_SMALL
    { TOKEN_EXPONENT, '%', TOKEN_EXPONENT },
#endif
};

int keys_code(int code)
{
    if (code == KEY_VARIABLES && use == KEYS_FUNCTION)
        return 'x';
    if (use == KEYS_NUMBER)             /* prefixes, not the memory's keys */
        switch (code) {
        case KEY_MEMORY_CLEAR:
            return KEY_MILLI;
        case KEY_MEMORY_ADD:
            return KEY_KILO;
        case KEY_MEMORY_SUBTRACT:
            return KEY_MEGA;
#ifdef CALC_PAGES
        case KEY_SECOND:
            return KEY_MILLI;
        case KEY_VARIABLES:
            return KEY_KILO;
        case KEY_ANGLE:
            return KEY_MEGA;
#endif
        }
    for (unsigned i = 0; layer != LAYER_MAIN && i < ARRAYLEN(layers); i++)
        if (layers[i].main == code)
            return layer == LAYER_SECOND ? layers[i].second
                                         : layers[i].variables;
    return code;
}

static const struct { unsigned char code; const char *label; } labels[] = {
    { KEY_EQUALS, SIGN_EQUALS }, { KEY_CLEAR, "C" },
    { KEY_BACKSPACE, SIGN_BACKSPACE }, { KEY_SIGN, SIGN_PLUS_MINUS },
    { KEY_E_POWER, "e" LABEL_RAISE "x" },
    { KEY_TEN_POWER, "10" LABEL_RAISE "x" },
    { KEY_MEMORY_CLEAR, "MC" }, { KEY_MEMORY_RECALL, "MR" },
    { KEY_MEMORY_ADD, "M+" }, { KEY_MEMORY_SUBTRACT, "M-" },
    { KEY_KILO, "k" }, { KEY_MEGA, "M" }, { KEY_MILLI, "m" },
    { KEY_SECOND, "2nd" }, { KEY_VARIABLES, "Var" },
    { '^', "x" LABEL_RAISE "y" }, { TOKEN_SQUARED, "x" LABEL_RAISE "2" },
    { TOKEN_CUBED, "x" LABEL_RAISE "3" }, { TOKEN_RECIPROCAL, "1/x" },
    { '!', "n!" }, { TOKEN_EXPONENT, "EE" },
    { KEY_MENU, "..." },
};

static const char *key_label(int code)
{
    static char name[8];
    unsigned length;

    code = keys_code(code);
    if (code == KEY_EQUALS && use != KEYS_CALCULATOR)
        return "OK";
    if (code == KEY_PAGE)
        return on_second_page ? "123" : "f(x)";
    if (code == KEY_ANGLE)
        return state.calculator.values.degrees ? "Deg" : "Rad";
    for (unsigned i = 0; i < ARRAYLEN(labels); i++)
        if (labels[i].code == code)
            return labels[i].label;
    /* "sin(" without its bracket */
    rb->strlcpy(name, token_label(code), sizeof(name));
    length = rb->strlen(name);
    if (length > 1 && name[length - 1] == '(')
        name[length - 1] = '\0';
    return name;
}

static bool key_is_on(int code)
{
    switch (code) {
    case KEY_SECOND:
        return layer == LAYER_SECOND;
    case KEY_VARIABLES:
        return layer == LAYER_VARIABLES;
    case KEY_MEMORY_CLEAR:
    case KEY_MEMORY_RECALL:
        return state.calculator.memory != 0;
    default:
        return false;
    }
}

static const struct keypad basic_keypad = {
    .keys = basic_keys, .columns = BASIC_COLUMNS,
    .rows = ARRAYLEN(basic_keys) / BASIC_COLUMNS,
    .low_first_row = BASIC_COLUMNS == 4,        /* the memory's */
    .label = key_label, .is_on = key_is_on, .first_id = ID_KEYS,
};
static const struct keypad scientific_keypad = {
    .keys = scientific_keys, .columns = SCIENTIFIC_COLUMNS,
    .rows = ARRAYLEN(scientific_keys) / SCIENTIFIC_COLUMNS,
    .label = key_label, .is_on = key_is_on, .first_id = ID_KEYS,
};

bool keys_are_scientific(void)
{
#ifdef CALC_PAGES
    return on_second_page;
#endif
    return use == KEYS_FUNCTION ||
           (use == KEYS_CALCULATOR && state.tab == TAB_SCIENTIFIC);
}

const struct keypad *keys_keypad(void)
{
    return keys_are_scientific() ? &scientific_keypad : &basic_keypad;
}

void keys_begin(enum keys_use new_use)
{
    use = new_use;
    layer = LAYER_MAIN;
    on_second_page = false;
}

void keys_turn_page(void)
{
    on_second_page = !on_second_page;
    layer = LAYER_MAIN;
}

/* ---- the layers ---- */

bool keys_change_layer(int code)
{
    enum keys_layer wanted = code == KEY_SECOND ? LAYER_SECOND
                                                : LAYER_VARIABLES;

    if (code != KEY_SECOND && code != KEY_VARIABLES)
        return false;
    layer = layer == wanted ? LAYER_MAIN : wanted;
    return true;
}

bool keys_leave_layer(int code)
{
    bool changes = layer != LAYER_MAIN || on_second_page;

    /* "store" waits for a variable */
    if (!changes || code == TOKEN_STORE)
        return false;
    layer = LAYER_MAIN;
    if (code != KEY_ANGLE)              /* a number or a sign comes next */
        on_second_page = false;
    return true;
}
