/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Checks the calculator's engine on a PC: known sums and errors, the maths
 * against the C library, and random keys. See the Makefile beside it. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../bits.h"
#include "../calculator.h"
#include "../editor.h"
#include "../equations.h"
#include "../evaluate.h"
#include "../maths.h"
#include "../number.h"
#include "../resistance.h"
#include "../units.h"
#include "plugintexts/calc.h"

static int checks, failures;

static void check(bool right, const char *what, const char *detail)
{
    checks++;
    if (!right) {
        failures++;
        printf("FAILED %s: %s\n", what, detail);
    }
}

static void check_text(const char *what, const char *got, const char *wanted)
{
    char detail[256];

    snprintf(detail, sizeof(detail), "got \"%s\", wanted \"%s\"", got, wanted);
    check(strcmp(got, wanted) == 0, what, detail);
}

/* ---- expressions, written out ---- */

static const struct { const char *name; char token; } names[] = {
    { "asin(", TOKEN_ASIN }, { "acos(", TOKEN_ACOS }, { "atan(", TOKEN_ATAN },
    { "sin(", TOKEN_SIN }, { "cos(", TOKEN_COS }, { "tan(", TOKEN_TAN },
    { "ln(", TOKEN_LN }, { "log(", TOKEN_LOG }, { "abs(", TOKEN_ABS },
    { "sqrt(", TOKEN_SQUARE_ROOT }, { "cbrt(", TOKEN_CUBE_ROOT },
    { "root", TOKEN_ROOT }, { "mod", TOKEN_MODULO },
    { "nCr", TOKEN_COMBINATIONS }, { "nPr", TOKEN_PERMUTATIONS },
    { "sq", TOKEN_SQUARED }, { "cu", TOKEN_CUBED },
    { "inv", TOKEN_RECIPROCAL }, { "pi", TOKEN_PI }, { "ans", TOKEN_ANSWER },
    { "e", TOKEN_EULER }, { "->", TOKEN_STORE },
};

static void to_tokens(const char *text, char *tokens)
{
    while (*text) {
        size_t used = 0;

        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]) && !used; i++)
            if (strncmp(text, names[i].name, strlen(names[i].name)) == 0) {
                used = strlen(names[i].name);
                *tokens++ = names[i].token;
            }
        if (used) {
            text += used;
            continue;
        }
        if (*text != ' ')
            *tokens++ = *text;
        text++;
    }
    *tokens = '\0';
}

static struct calc_values values = {
    .variables = { 3, 10, -2, 0.5, 7 }, .answer = 42, .degrees = true,
};

static struct calc_result evaluate_text(const char *text)
{
    char tokens[128];

    to_tokens(text, tokens);
    return evaluate(tokens, &values);
}

struct sum { const char *text, *result; };

static const struct sum sums[] = {
    /* the four operations and rounding */
    { "1+1", "2" }, { "0.1+0.2", "0.3" }, { "0.1+0.2-0.3", "0" },
    { "1.1+2.2-3.3", "0" }, { "1-0.9", "0.1" }, { "1-0.9-0.1", "0" },
    { "4.35*100", "435" }, { "1.15*100", "115" }, { "0.07*100", "7" },
    { "1/3", "0.333333333333" }, { "2/3", "0.666666666667" },
    { "1/3*3", "1" }, { "2/3*3", "2" }, { "10/4", "2.5" }, { "7-10", "-3" },
    { "2+3*4", "14" }, { "2*3+4", "10" }, { "10-4-3", "3" },
    { "100/10/5", "2" }, { "2-3+4", "3" }, { "12/4*3", "9" },
    { "1.5+1.5", "3" }, { ".5+.5", "1" }, { "5.", "5" }, { "007", "7" },
    { "1000000*1000000", "1000000000000" }, { "99999*99999", "9999800001" },
    { "123456789*987654321", "1.21932631113E17" },
    { "999999999999999", "999999999999999" },
    { "999999999999999+1", "1E15" }, { "0.000001", "0.000001" },
    { "0.0000001", "0.0000001" }, { "0.00000001", "1E-8" },
    { "0.000123456789012345", "0.000123456789012" },
    { "1E3", "1000" }, { "1.5E-3", "0.0015" }, { "2E20*3", "6E20" },
    { "1E-300*1E-300", "0" }, { "1E300", "1E300" }, { "1E-300", "1E-300" },
    { "9.99999999999999", "10" }, { "99.99999999999", "100" },
    { "0.1*3", "0.3" }, { "0.3/0.1", "3" }, { "19.99*3", "59.97" },
    { "1E15+0.3", "1E15" }, { "5-5", "0" }, { "0*-1", "0" }, { "-0", "0" },
    /* signs */
    { "-5", "-5" }, { "-5+3", "-2" }, { "5*-3", "-15" }, { "5--3", "8" },
    { "5+-3", "2" }, { "-5*-5", "25" }, { "-(2+3)", "-5" }, { "--5", "5" },
    { "6/-2", "-3" }, { "-2^2", "-4" }, { "(-2)^2", "4" }, { "-3sq", "-9" },
    { "(-3)sq", "9" }, { "2^-1", "0.5" }, { "2^-1*4", "2" },
    { "2^-3^0", "0.5" }, { "-2pi", "-6.28318530718" }, { "4--", NULL },
    /* percent */
    { "50%", "0.5" }, { "200+10%", "220" }, { "200-10%", "180" },
    { "200*10%", "20" }, { "200/10%", "2000" }, { "10%+5", "5.1" },
    { "100+10%+10%", "121" }, { "50+50+10%", "110" }, { "80-25%", "60" },
    { "100+5%*2", "100.1" }, { "100+(5%)", "100.05" }, { "10%%", "0.001" },
    { "200+-10%", "180" }, { "10%*200", "20" }, { "2*(50+10%)", "110" },
    { "19.99+20%", "23.988" }, { "5%^2", "0.0025" },
    /* powers and roots */
    { "2^10", "1024" }, { "2^3^2", "512" }, { "2*3^2", "18" },
    { "2^0.5", "1.41421356237" }, { "9^0.5", "3" }, { "8^(1/3)", "2" },
    { "27^(2/3)", "9" }, { "0^0", "1" }, { "0^5", "0" }, { "5^0", "1" },
    { "(-2)^3", "-8" }, { "(-2)^-3", "-0.125" }, { "10^15", "1E15" },
    { "10^14", "100000000000000" }, { "10^-3", "0.001" }, { "10^300", "1E300" },
    { "1.0001^10000", "2.71814592682" }, { "2^1000", "1.07150860719E301" },
    { "(-1)^2001", "-1" }, { "(-1)^2002", "1" }, { "(-1)^10001", "-1" },
    { "5sq", "25" }, { "2cu", "8" }, { "4inv", "0.25" }, { "3sq+4sq", "25" },
    { "2^3sq", "512" }, { "2^3!", "64" }, { "3sq^2", "81" },
    { "sqrt(16)", "4" }, { "sqrt(2)", "1.41421356237" }, { "sqrt(0)", "0" },
    { "sqrt(2)sq", "2" }, { "sqrt(2)*sqrt(2)", "2" }, { "sqrt(1E-20)", "1E-10" },
    { "sqrt(1E200)", "1E100" }, { "cbrt(27)", "3" }, { "cbrt(-8)", "-2" },
    { "cbrt(0)", "0" }, { "3root8", "2" }, { "3root-8", "-2" },
    { "2root9", "3" }, { "4root16", "2" }, { "5root100000", "10" },
    { "2*3root8", "4" }, { "10root1024", "2" }, { "0.5root3", "9" },
    /* brackets and multiplications not written */
    { "(1+2)*3", "9" }, { "((2))", "2" }, { "2(3)", "6" }, { "(2)(3)", "6" },
    { "(2)3", "6" }, { "2pi", "6.28318530718" }, { "1/2pi", "0.159154943092" },
    { "1/2*pi", "1.57079632679" }, { "6/2(1+2)", "1" }, { "2x", "6" },
    { "2x^2", "18" }, { "xA", "30" }, { "2sqrt(9)", "6" }, { "2sin(30", "1" },
    { "(1+2", "3" }, { "2*(3+(4", "14" }, { "sqrt(sqrt(16", "2" },
    { "(((((((((((1+1)))))))))))", "2" }, { "xsq", "9" }, { "2pisq", "19.7392088022" },
    { "3(4)5", "60" }, { "5!2", "240" },
    /* trigonometry in degrees */
    { "sin(0)", "0" }, { "sin(30)", "0.5" }, { "sin(90)", "1" },
    { "sin(180)", "0" }, { "sin(270)", "-1" }, { "sin(360)", "0" },
    { "sin(-30)", "-0.5" }, { "sin(45)", "0.707106781187" },
    { "cos(0)", "1" }, { "cos(60)", "0.5" }, { "cos(90)", "0" },
    { "cos(180)", "-1" }, { "cos(120)", "-0.5" }, { "tan(45)", "1" },
    { "tan(135)", "-1" }, { "tan(0)", "0" }, { "tan(60)", "1.73205080757" },
    { "sin(3600030)", "0.5" }, { "asin(1)", "90" }, { "asin(0.5)", "30" },
    { "asin(-1)", "-90" }, { "acos(0.5)", "60" }, { "acos(-1)", "180" },
    { "acos(1)", "0" }, { "acos(0)", "90" }, { "atan(1)", "45" },
    { "atan(-1)", "-45" }, { "atan(0)", "0" }, { "atan(1E10)", "89.9999999943" },
    { "sin(30)sq+cos(30)sq", "1" }, { "asin(sin(40))", "40" },
    { "tan(89.9)", "572.957213354" },
    /* logarithms */
    { "ln(e)", "1" }, { "ln(1)", "0" }, { "ln(2)", "0.69314718056" },
    { "log(1000)", "3" }, { "log(0.001)", "-3" }, { "log(1E300)", "300" },
    { "log(2)", "0.301029995664" }, { "e^2", "7.38905609893" },
    { "e^ln(5)", "5" }, { "10^log(7)", "7" }, { "e^-1", "0.367879441171" },
    { "ln(10)/ln(10)", "1" }, { "e", "2.71828182846" }, { "log(1E-300)", "-300" },
    /* counting */
    { "5!", "120" }, { "0!", "1" }, { "20!", "2.43290200818E18" },
    { "170!", "7.25741561531E306" }, { "3!!", "720" }, { "-3!", "-6" },
    { "5nCr2", "10" }, { "49nCr6", "13983816" }, { "5nPr2", "20" },
    { "2nCr5", "0" }, { "2*5nCr2", "20" }, { "10nCr0", "1" },
    { "1000nCr2", "499500" }, { "17mod5", "2" }, { "-7mod3", "2" },
    { "7mod-3", "-2" }, { "5.5mod2", "1.5" }, { "0.3mod0.1", "0" },
    { "10+7mod4", "13" }, { "abs(-5)", "5" }, { "abs(3-10)", "7" },
    /* names */
    { "pi", "3.14159265359" }, { "ans", "42" }, { "ans/2", "21" },
    { "x+1", "4" }, { "A*B", "-20" }, { "CD", "3.5" }, { "-Bsq", "-4" },
    { "2ans", "84" }, { "5->A", "5" }, { "x+1->x", "4" },
};

static void check_sums(void)
{
    for (size_t i = 0; i < sizeof(sums) / sizeof(sums[0]); i++) {
        struct calc_result result = evaluate_text(sums[i].text);
        char text[NUMBER_TEXT_SIZE];

        if (!sums[i].result) {
            check(result.error, sums[i].text, "wanted an error");
            continue;
        }
        if (result.error) {
            check(false, sums[i].text, "an error");
            continue;
        }
        number_format(text, result.value, NUMBER_SHOWN_DIGITS);
        check_text(sums[i].text, text, sums[i].result);
    }
}

static const struct { const char *text; enum calc_error error; int position; }
bad_sums[] = {
    { "", CALC_EMPTY, 0 }, { "5+", CALC_INCOMPLETE, 2 },
    { "(", CALC_INCOMPLETE, 1 }, { "-", CALC_INCOMPLETE, 1 },
    { "sin(", CALC_INCOMPLETE, 1 }, { "2*(3+", CALC_INCOMPLETE, 5 },
    { "5->", CALC_INCOMPLETE, 2 }, { "5)", CALC_MISSING_BRACKET, 1 },
    { "(1+2))", CALC_MISSING_BRACKET, 5 }, { ")", CALC_MISPLACED, 0 },
    { "()", CALC_MISPLACED, 1 }, { "*5", CALC_MISPLACED, 0 },
    { "5+*3", CALC_MISPLACED, 2 }, { "%", CALC_MISPLACED, 0 },
    { "5+%", CALC_MISPLACED, 2 }, { "->A", CALC_MISPLACED, 0 },
    { "5->6", CALC_MISPLACED, 2 }, { "5->A+1", CALC_MISPLACED, 2 },
    { "5?3", CALC_MISPLACED, 1 }, { "1.2.3", CALC_BAD_NUMBER, 0 },
    { ".", CALC_BAD_NUMBER, 0 }, { "5E", CALC_BAD_NUMBER, 0 },
    { "5E-", CALC_BAD_NUMBER, 0 }, { "E5", CALC_BAD_NUMBER, 0 },
    { "5E3.2", CALC_BAD_NUMBER, 3 }, { "1/0", CALC_DIVIDE_BY_ZERO, 1 },
    { "5/(3-3)", CALC_DIVIDE_BY_ZERO, 1 }, { "0inv", CALC_DIVIDE_BY_ZERO, 1 },
    { "0^-1", CALC_DIVIDE_BY_ZERO, 1 }, { "5mod0", CALC_DIVIDE_BY_ZERO, 1 },
    { "0root5", CALC_DIVIDE_BY_ZERO, 1 }, { "1/(0.3-0.1-0.2)",
      CALC_DIVIDE_BY_ZERO, 1 }, { "sqrt(-1)", CALC_NOT_REAL, 0 },
    { "2+sqrt(-1)", CALC_NOT_REAL, 2 }, { "(-8)^0.5", CALC_NOT_REAL, 4 },
    { "2root-4", CALC_NOT_REAL, 1 }, { "ln(-1)", CALC_NOT_REAL, 0 },
    { "asin(2)", CALC_NOT_REAL, 0 }, { "acos(-1.1)", CALC_NOT_REAL, 0 },
    { "ln(0)", CALC_UNDEFINED, 0 }, { "log(0)", CALC_UNDEFINED, 0 },
    { "tan(90)", CALC_UNDEFINED, 0 }, { "tan(-270)", CALC_UNDEFINED, 0 },
    { "1.5!", CALC_WHOLE_ONLY, 3 }, { "(-1)!", CALC_WHOLE_ONLY, 4 },
    { "5nCr1.5", CALC_WHOLE_ONLY, 1 }, { "171!", CALC_TOO_LARGE, 3 },
    { "1E300*1E300", CALC_TOO_LARGE, 5 }, { "9E999", CALC_TOO_LARGE, 0 },
    { "10^1000", CALC_TOO_LARGE, 2 }, { "sin(1E12)", CALC_TOO_LARGE, 0 },
    { "10^309", CALC_TOO_LARGE, 2 }, { "5000nCr2500", CALC_TOO_LARGE, 4 },
};

static void check_errors(void)
{
    for (size_t i = 0; i < sizeof(bad_sums) / sizeof(bad_sums[0]); i++) {
        struct calc_result result = evaluate_text(bad_sums[i].text);
        char detail[96];

        snprintf(detail, sizeof(detail), "error %d at %d", result.error,
                 result.position);
        check(result.error == bad_sums[i].error &&
              result.position == bad_sums[i].position &&
              result.value == 0 && result.store_to == -1,
              bad_sums[i].text, detail);
    }
    /* deep nesting is refused, not a crash */
    char deep[200];
    memset(deep, '(', sizeof(deep));
    deep[sizeof(deep) - 1] = '\0';
    check(evaluate(deep, &values).error == CALC_TOO_DEEP, "nesting", "");

    values.degrees = false;
    check(evaluate_text("tan(pi/2)").error == CALC_UNDEFINED, "tan(pi/2)", "");
    check(evaluate_text("sin(pi)").value == 0, "sin(pi)", "");
    check(evaluate_text("sin(pi/6)").value == 0.5, "sin(pi/6)", "");
    values.degrees = true;
    check(evaluate_text("5->B").store_to == 2, "store", "");
    check(evaluate_text("sin((3").open_brackets == 2, "open brackets", "");
}

/* ---- the maths against the C library ---- */

static double worst;

static void compare(const char *what, double got, double wanted, double allowed)
{
    char detail[128];
    double error = fabs(got - wanted) / fmax(fabs(wanted), 1e-3);

    worst = fmax(worst, error);
    snprintf(detail, sizeof(detail), "%.17g, wanted %.17g", got, wanted);
    check(error <= allowed, what, detail);
}

static double random_between(double low, double high)
{
    return low + (high - low) * (rand() / (double)RAND_MAX);
}

static void check_maths(void)
{
    for (int i = 0; i < 20000; i++) {
        double x = random_between(-50, 50);
        double size = pow(10, random_between(-200, 200));
        double unit = random_between(-1, 1);

        compare("exp", maths_exp(x), exp(x), 2e-15);
        compare("log", maths_log(size), log(size), 2e-15);
        compare("square root", maths_square_root(size), sqrt(size), 1e-15);
        compare("sin", maths_sin(x, false), sin(x), 3e-15);
        compare("cos", maths_cos(x, false), cos(x), 3e-15);
        compare("atan", maths_atan(x, false), atan(x), 3e-15);
        compare("asin", maths_asin(unit, false), asin(unit), 3e-15);
        compare("acos", maths_acos(unit, false), acos(unit), 3e-15);
        compare("power", maths_power(fabs(x), unit * 20),
                pow(fabs(x), unit * 20), 3e-14);
        compare("root", maths_root(3, x), cbrt(x), 2e-15);
    }
    printf("largest error of the maths: %.2g\n", worst);
}

/* ---- numbers and text ---- */

static void check_numbers(void)
{
    static const char *const grouped[][2] = {
        { "1", "1" }, { "999", "999" }, { "1000", "1,000" },
        { "-1000", "-1,000" }, { "-100", "-100" },
        { "1234567.891", "1,234,567.891" }, { "1.5E20", "1.5E20" },
        { "999999999999999", "999,999,999,999,999" }, { "0.12345", "0.12345" },
        { "-999999999999999", "-999,999,999,999,999" }, { "", "" },
    };
    char text[NUMBER_TEXT_SIZE];

    for (size_t i = 0; i < sizeof(grouped) / sizeof(grouped[0]); i++) {
        strcpy(text, grouped[i][0]);
        number_group(text);
        check_text("grouping", text, grouped[i][1]);
    }
    /* what is written is read again as the same, and matches printf */
    for (int i = 0; i < 100000; i++) {
        double x = random_between(-10, 10) * pow(10, (int)random_between(-290, 290));
        double again, expected;
        char reference[64];

        number_format(text, x, NUMBER_SHOWN_DIGITS);
        check(number_parse(text + (x < 0), strlen(text + (x < 0)), &again),
              "read again", text);
        snprintf(reference, sizeof(reference), "%.*e",
                 NUMBER_SHOWN_DIGITS - 1, fabs(x));
        expected = strtod(reference, NULL);
        /* one in the last digit: a tie may round either way */
        check(fabs(again - expected) <= expected * 1.1e-11, "formatting", text);
        number_group(text);
    }
}

/* ---- typing ---- */

static void check_typed(const char *keys, const char *wanted)
{
    struct editor editor;
    char tokens[128];

    editor_clear(&editor);
    to_tokens(keys, tokens);
    for (const char *key = tokens; *key; key++)
        if (*key == '<')
            editor_backspace(&editor);
        else if (*key == '~')
            editor_change_sign(&editor);
        else if (*key == '[')
            editor_move(&editor, -1);
        else
            editor_type(&editor, *key);
    to_tokens(wanted, tokens);
    check_text(keys, editor.tokens, tokens);
}

static void check_editor(void)
{
    static const char *const typed[][2] = {
        { "12", "12" }, { "05", "5" }, { "00", "0" }, { "0.05", "0.05" },
        { ".5", "0.5" }, { "1..5", "1.5" }, { "1.2.3", "1.23" },
        { "+5", "0+5" }, { "*", "0*" }, { "-5", "-5" }, { "5+*3", "5*3" },
        { "5+-3", "5-3" }, { "5*-3", "5*-3" }, { "5*--3", "5*-3" },
        { "5*-+3", "5+3" }, { "(+", "(" }, { "(-", "(-" }, { "(-+", "(" },
        { "%", "" }, { "5%", "5%" }, { ")", "" }, { "(5)", "(5)" },
        { "5E3", "5E3" }, { "5E-3", "5E-3" }, { "5E+3", "5E3" },
        { "5EE3", "5E3" }, { "E3", "1E3" }, { "5E1234", "5E123" },
        { "5E.", "5E" }, { "1234567890123456", "123456789012345" },
        { "12<", "1" }, { "<", "" }, { "sin(<", "" }, { "sin(30", "sin(30" },
        { "0sin(", "sin(" }, { "10sin(", "10sin(" }, { "5~", "-5" },
        { "5~~", "5" }, { "5+3~", "5+-3" }, { "5-3~", "5--3" },
        { "5-3~~", "5-3" }, { "~5", "-5" }, { "5%~", "-5%" },
        { "2E-3~", "-2E-3" }, { "(5)~", "(5)" }, { "13[2", "123" },
        { "5+[[3", "35+" }, { "0-5", "0-5" }, { "5!!", "5!!" },
    };

    for (size_t i = 0; i < sizeof(typed) / sizeof(typed[0]); i++)
        check_typed(typed[i][0], typed[i][1]);

    struct editor editor;
    editor_set_number(&editor, -5, '^');
    check_text("goes on", editor.tokens, "(-5)");
    editor_set_number(&editor, -5, '+');
    check_text("goes on", editor.tokens, "-5");
    editor_set_number(&editor, 1.0 / 3, '*');
    check_text("goes on", editor.tokens, "0.333333333333333");
}

static char random_token(void);

/* ---- the keys together ---- */

/* Digits and operators as they are, and: = C clear, < backspace, ~ sign,
 * R S P M the memory's recall, clear, plus and minus, k kilo, t 10^ */
static int code_of(char key)
{
    static const struct { char key; int code; } codes[] = {
        { '=', KEY_EQUALS }, { 'c', KEY_CLEAR }, { '<', KEY_BACKSPACE },
        { '~', KEY_SIGN }, { 'R', KEY_MEMORY_RECALL },
        { 'S', KEY_MEMORY_CLEAR }, { 'P', KEY_MEMORY_ADD },
        { 'M', KEY_MEMORY_SUBTRACT }, { 'k', KEY_KILO },
        { 't', KEY_TEN_POWER }, { 'q', TOKEN_SQUARED }, { 'a', TOKEN_ANSWER },
        { 's', TOKEN_SIN }, { '>', TOKEN_STORE },
    };

    for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); i++)
        if (codes[i].key == key)
            return codes[i].code;
    return key;
}

static const struct { const char *keys, *shown; int history; } sessions[] = {
    { "", "0", 0 }, { "12+34=", "46", 1 }, { "12+34", "46", 0 },
    { "12+", "12", 0 }, { "1234.50", "1,234.50", 0 }, { "5=", "5", 0 },
    { "5+3==", "11", 2 }, { "5+3===", "14", 3 }, { "10/4==", "0.625", 2 },
    { "5-3--", "2", 0 }, { "2+3=*4=", "20", 2 }, { "2+3=4", "4", 1 },
    { "2-5=q=", "9", 2 }, { "1/3=*3=", "1", 2 }, { "2+3=~", "-5", 1 },
    { "2+3=<<7=", "9", 2 }, { "5c", "0", 0 }, { "200+10%=", "220", 1 },
    { "5P3PR", "8", 0 }, { "5P3MR", "2", 0 }, { "5PSR", "0", 0 },
    { "3M2-R=", "5", 1 }, { "5P2+3=PR", "10", 1 }, { "9P12R", "9", 0 },
    { "4.7k", "4.7E3", 0 }, { "4.7k=", "4,700", 0 }, { "5t2=", "500", 1 },
    { "s30=", "0.5", 1 }, { "7>A=A+1=", "8", 2 }, { "2+3=a+a=", "10", 2 },
    { "1/0", "1", 0 }, { "8=", "8", 0 }, { "0.1+0.2=", "0.3", 1 },
    { "1234567*1000=", "1,234,567,000", 1 },
};

static void check_sessions(void)
{
    for (size_t i = 0; i < sizeof(sessions) / sizeof(sessions[0]); i++) {
        struct calculator calculator;
        struct history history = { .count = 0 };
        char text[NUMBER_TEXT_SIZE];

        calculator_reset(&calculator);
        for (const char *key = sessions[i].keys; *key; key++)
            calculator_press(&calculator, code_of(*key), &history);
        calculator_shown_text(&calculator, text);
        check_text(sessions[i].keys, text, sessions[i].shown);
        check(history.count == sessions[i].history, "history",
              sessions[i].keys);
    }
    /* an error stays until a key, and the expression with it */
    struct calculator calculator;
    calculator_reset(&calculator);
    calculator_press(&calculator, '1', NULL);
    calculator_press(&calculator, '/', NULL);
    calculator_press(&calculator, '0', NULL);
    calculator_press(&calculator, KEY_EQUALS, NULL);
    check(calculator.error == CALC_DIVIDE_BY_ZERO, "1/0=", "");
    calculator_press(&calculator, '5', NULL);
    check(!calculator.error, "after an error", "");
}

static void check_random_keys(void)
{
    static struct history history;
    static struct calculator calculator;
    char text[NUMBER_TEXT_SIZE];

    calculator_reset(&calculator);
    for (int i = 0; i < 600000; i++) {
        int code = rand() % 3 ? random_token() : 128 + rand() % 18;

        if (rand() % 50 == 0 && history.count > 0)
            calculator_edit(&calculator, history_get(&history,
                                             rand() % history.count)->tokens);
        calculator_press(&calculator, code, &history);
        calculator_shown_text(&calculator, text);
        check(strlen(text) < sizeof(text) && isfinite(calculator.shown),
              "random keys", text);
    }
}

/* ---- the pages ---- */

static void type_number(struct bits *bits, const char *digits)
{
    for (; *digits; digits++)
        bits_type(bits, *digits <= '9' ? *digits - '0' : *digits - 'A' + 10);
}

static void check_bits_sum(int width, bool is_signed, int base, const char *a,
                           enum bits_operation operation, const char *b,
                           const char *wanted)
{
    struct bits bits;
    char text[BITS_TEXT_SIZE];

    bits_reset(&bits);
    bits.width = width;
    bits.is_signed = is_signed;
    bits.base = base;
    if (*a == '-') {
        type_number(&bits, a + 1);
        bits_negate(&bits);
    } else
        type_number(&bits, a);
    bits_operate(&bits, operation);
    type_number(&bits, b);
    check(bits_equals(&bits), "bits", "equals");
    bits_format(&bits, bits.value, base, text);
    check(bits_is_valid(&bits), "bits", "valid");
    check_text("bits", text, wanted);
}

static void check_bits(void)
{
    check_bits_sum(8, true, 10, "100", BITS_ADD, "100", "-56");
    check_bits_sum(8, false, 10, "200", BITS_ADD, "100", "44");
    check_bits_sum(32, true, 16, "DEADBEEF", BITS_AND, "FFFF", "BEEF");
    check_bits_sum(16, true, 16, "F0F0", BITS_XOR, "FFFF", "F0F");
    check_bits_sum(16, true, 2, "1100", BITS_OR, "11", "1111");
    check_bits_sum(8, true, 10, "-8", BITS_SHIFT_RIGHT, "1", "-4");
    check_bits_sum(8, false, 16, "F0", BITS_SHIFT_RIGHT, "4", "F");
    check_bits_sum(8, true, 10, "1", BITS_SHIFT_LEFT, "7", "-128");
    check_bits_sum(64, false, 10, "1", BITS_SHIFT_LEFT, "63",
                   "9,223,372,036,854,775,808");
    check_bits_sum(32, true, 10, "1", BITS_SHIFT_LEFT, "99", "0");
    check_bits_sum(32, true, 10, "-7", BITS_DIVIDE, "2", "-3");
    check_bits_sum(32, true, 10, "65536", BITS_MULTIPLY, "65536", "0");
    check_bits_sum(64, true, 10, "9223372036854775807", BITS_ADD, "1",
                   "-9,223,372,036,854,775,808");
    check_bits_sum(8, true, 8, "177", BITS_SUBTRACT, "1", "176");

    struct bits bits;
    char text[BITS_TEXT_SIZE];
    bits_reset(&bits);
    bits.width = 64;
    bits_invert(&bits);
    bits_format(&bits, bits.value, 2, text);
    check(strlen(text) == 79, "64 ones", text);
    bits_set_width(&bits, 8);
    bits_format(&bits, bits.value, 10, text);
    check_text("narrower", text, "-1");
    bits_operate(&bits, BITS_DIVIDE);
    bits_type(&bits, 0);
    check(!bits_equals(&bits), "bits", "division by zero");
    bits_clear(&bits);
    check(bits_type(&bits, 12) == false && bits_type(&bits, 9), "digit", "");
    check(bits_type(&bits, 9) && !bits_type(&bits, 9), "99 fits, 999 not", "");
}

static const struct unit *find_unit(ui_text_id name)
{
    for (int kind = 0; kind < unit_kind_count; kind++)
        for (int i = 0; i < unit_kinds[kind].count; i++)
            if (unit_kinds[kind].units[i].name == name)
                return &unit_kinds[kind].units[i];
    return NULL;
}

static void check_units(void)
{
    static const struct {
        double value;
        ui_text_id from, to;
        const char *result;
    } conversions[] = {
        { 1, CALC_MILES, CALC_KILOMETRES, "1.609344" },
        { 5, CALC_KILOMETRES, CALC_MILES, "3.10685596119" },
        { 12, CALC_INCHES, CALC_CENTIMETRES, "30.48" },
        { 0, CALC_CELSIUS, CALC_FAHRENHEIT, "32" },
        { 32, CALC_FAHRENHEIT, CALC_CELSIUS, "0" },
        { 100, CALC_CELSIUS, CALC_FAHRENHEIT, "212" },
        { -40, CALC_CELSIUS, CALC_FAHRENHEIT, "-40" },
        { 0, CALC_KELVIN, CALC_CELSIUS, "-273.15" },
        { 98.6, CALC_FAHRENHEIT, CALC_CELSIUS, "37" },
        { 1, CALC_KIBIBYTES, CALC_BYTES, "1024" },
        { 1, CALC_GIBIBYTES, CALC_MEGABYTES, "1073.741824" },
        { 30, CALC_US_MILES_A_GALLON, CALC_LITRES_PER_100_KM,
          "7.84048611111" },
        { 5, CALC_LITRES_PER_100_KM, CALC_KILOMETRES_A_LITRE, "20" },
        { 100, CALC_KILOMETRES_AN_HOUR, CALC_MILES_AN_HOUR, "62.1371192237" },
        { 180, CALC_DEGREES, CALC_RADIANS, "3.14159265359" },
        { 1, CALC_KILOWATT_HOURS, CALC_KILOJOULES, "3600" },
        { 1, CALC_UK_GALLONS, CALC_LITRES, "4.54609" },
        { 1, CALC_ACRES, CALC_HECTARES, "0.40468564224" },
    };
    double result;

    for (size_t i = 0; i < sizeof(conversions) / sizeof(conversions[0]); i++) {
        char text[NUMBER_TEXT_SIZE];
        bool done = unit_convert(conversions[i].value,
                                 find_unit(conversions[i].from),
                                 find_unit(conversions[i].to), &result);
        number_format(text, result, NUMBER_SHOWN_DIGITS);
        check(done, "conversion", conversions[i].result);
        check_text("conversion", text, conversions[i].result);
    }
    check(!unit_convert(0, find_unit(CALC_US_MILES_A_GALLON),
                        find_unit(CALC_LITRES_PER_100_KM), &result),
          "0 mpg", "");
    for (int kind = 0; kind < unit_kind_count; kind++)
        check(unit_kinds[kind].usual_from < unit_kinds[kind].count &&
              unit_kinds[kind].usual_to < unit_kinds[kind].count,
              "usual units", "");
}

static void check_resistors(void)
{
    static const struct { double ohms; int count; const char *text; } parts[] = {
        { 4700, 4, "4.7k" }, { 4.7, 4, "4.7" }, { 0.47, 4, "0.47" },
        { 1e6, 4, "1M" }, { 220, 4, "220" }, { 4990, 5, "4.99k" },
        { 1.5, 5, "1.5" }, { 0, 4, "0" }, { 9.9e10, 4, "99G" },
        { 999, 4, "1k" }, { 12345, 5, "12.3k" }, { 10, 5, "10" },
    };

    for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
        struct resistor resistor = { .bands = { 0 }, .count = parts[i].count };
        char text[NUMBER_TEXT_SIZE];

        resistor.bands[parts[i].count - 1] = BAND_GOLD;
        check(resistor_set_ohms(&resistor, parts[i].ohms), "bands",
              parts[i].text);
        check(resistor_is_valid(&resistor), "valid bands", parts[i].text);
        resistance_format(text, resistor_ohms(&resistor));
        check_text("bands", text, parts[i].text);
        check(resistor_tolerance(&resistor) == 5, "tolerance", "");
        resistor_set_count(&resistor, 9 - parts[i].count);
        check(resistor_is_valid(&resistor), "other count", parts[i].text);
    }
    struct resistor resistor = { .bands = { 0, 0, 0, BAND_GOLD }, .count = 4 };
    check(!resistor_set_ohms(&resistor, 1e12), "too large", "");
    check(resistance_at_least(150, 12) == 150, "150 E12", "");
    check(resistance_at_least(151, 12) == 180, "151 E12", "");
    check(resistance_at_least(9.2, 24) == 10, "9.2 E24", "");
    check(resistance_nearest(4600, 24) == 4700, "4600 E24", "");
    check(resistance_nearest(1000, 12) == 1000, "1000 E12", "");
}

static bool cubic(double x, double *y) { *y = x * x * x - 2; return true; }
static bool touches(double x, double *y) { *y = (x - 3) * (x - 3); return true; }
static bool never(double x, double *y) { *y = x * x + 1; return true; }
static bool jumps(double x, double *y) { *y = 1 / x; return x != 0; }
static bool logarithm(double x, double *y)
{
    *y = x > 0 ? log(x) - 5 : 0;
    return x > 0;
}

static void check_equations(void)
{
    double x, y;

    check(solve_quadratic(1, -3, 2, &x, &y) == ROOTS_TWO && x == 1 && y == 2,
          "x2-3x+2", "");
    check(solve_quadratic(1, 2, 1, &x, &y) == ROOTS_ONE && x == -1, "(x+1)2", "");
    check(solve_quadratic(1, 2, 5, &x, &y) == ROOTS_COMPLEX && x == -1 && y == 2,
          "x2+2x+5", "");
    check(solve_quadratic(0, 2, -8, &x, &y) == ROOTS_ONE && x == 4, "2x-8", "");
    check(solve_quadratic(0, 0, 1, &x, &y) == ROOTS_NONE, "1=0", "");
    check(solve_quadratic(0, 0, 0, &x, &y) == ROOTS_ALL, "0=0", "");
    check(solve_quadratic(1, 0, -4, &x, &y) == ROOTS_TWO && x == -2 && y == 2,
          "x2-4", "");
    check(solve_quadratic(1, 5, 0, &x, &y) == ROOTS_TWO && x == -5 && y == 0,
          "x2+5x", "");
    check(solve_quadratic(-1, -1e8, 1, &x, &y) == ROOTS_TWO &&
          fabs(y - 1e-8) < 1e-22, "small root", "");

    check(solve_pair((double[]){ 2, 1, 5 }, (double[]){ 1, -1, 1 }, &x, &y) ==
          ROOTS_ONE && x == 2 && y == 1, "pair", "");
    check(solve_pair((double[]){ 1, 1, 1 }, (double[]){ 2, 2, 3 }, &x, &y) ==
          ROOTS_NONE, "parallel", "");
    check(solve_pair((double[]){ 1, 1, 1 }, (double[]){ 2, 2, 2 }, &x, &y) ==
          ROOTS_ALL, "the same line", "");
    check(solve_pair((double[]){ 0, 0, 1 }, (double[]){ 0, 0, 0 }, &x, &y) ==
          ROOTS_NONE, "0=1", "");

    check(solve_function(cubic, 0, &x) && fabs(x - cbrt(2)) < 1e-14, "cubic", "");
    check(solve_function(touches, 0, &x) && fabs(x - 3) < 1e-9, "touches", "");
    check(!solve_function(never, 0, &x), "no root", "");
    check(!solve_function(jumps, 0.7, &x), "a jump", "");
    check(solve_function(logarithm, 1, &x) && fabs(x - exp(5)) < 1e-11,
          "logarithm", "");
}

/* ---- anything at all: only that nothing breaks ---- */

static char random_token(void)
{
    static const char keys[] = "0123456789.E+-*/^()!%xABCD";
    int pick = rand() % (sizeof(keys) - 1 + 24);

    return pick < (int)sizeof(keys) - 1 ? keys[pick]
                                        : pick - (int)sizeof(keys) + 2;
}

static void check_result(const char *tokens)
{
    struct calc_result result = evaluate(tokens, &values);
    char text[NUMBER_TEXT_SIZE];

    check(isfinite(result.value), "random", "not finite");
    check(result.position >= 0 && result.position <= (int)strlen(tokens),
          "random", "position");
    number_format(text, result.value, NUMBER_SHOWN_DIGITS);
    number_group(text);
}

static void check_random(void)
{
    char tokens[EDITOR_MAX_TOKENS + 1];

    for (int round = 0; round < 300000; round++) {
        int length = rand() % sizeof(tokens);
        bool any_byte = round % 4 == 0;

        for (int i = 0; i < length; i++)
            tokens[i] = any_byte ? 1 + rand() % 255 : random_token();
        tokens[length] = '\0';
        check_result(tokens);
    }
    for (int round = 0; round < 30000; round++) {
        struct editor editor;

        editor_clear(&editor);
        for (int key = 0; key < 120; key++) {
            switch (rand() % 12) {
            case 0: editor_backspace(&editor); break;
            case 1: editor_move(&editor, rand() % 7 - 3); break;
            case 2: editor_change_sign(&editor); break;
            default: editor_type(&editor, random_token()); break;
            }
            check((int)strlen(editor.tokens) == editor.length &&
                  editor.cursor >= 0 && editor.cursor <= editor.length,
                  "editor", "lengths");
        }
        check_result(editor.tokens);
    }
}

int main(void)
{
    srand(1);
    check_sums();
    check_errors();
    check_maths();
    check_numbers();
    check_editor();
    check_bits();
    check_units();
    check_resistors();
    check_equations();
    check_random();
    check_sessions();
    check_random_keys();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
