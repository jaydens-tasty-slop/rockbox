/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Searches as a player would type them. The names are read from the
 * translations: "search_test FOLDER_OF_LANG_FILES". */
#include "../search.h"
#include "lib/ui/ui_texts.h"
#include "testing/check.h"
#include "plugintexts/periodic_table.h"

#define NAME_SIZE 64

static const char *folder;
static char names[ELEMENT_COUNT][NAME_SIZE];
static char second_names[3][NAME_SIZE];     /* aluminium, sulfur, caesium */

const char *ui_tr(int id)
{
    switch (id) {
    case ELEMENT_ALSO_ALUMINIUM:
        return second_names[0];
    case ELEMENT_ALSO_SULFUR:
        return second_names[1];
    case ELEMENT_ALSO_CAESIUM:
        return second_names[2];
    default:
        return names[id - ELEMENT_HYDROGEN];
    }
}

/* The next line that begins so, without that and the quote at its end */
static bool read_line_after(FILE *file, const char *start, char *text)
{
    char line[2000];

    while (fgets(line, sizeof(line), file)) {
        if (strncmp(line, start, strlen(start)) != 0)
            continue;
        snprintf(text, NAME_SIZE, "%s", line + strlen(start));
        text[strcspn(text, "\"\n")] = '\0';
        return true;
    }
    return false;
}

/* The names stand in the file in the order of the elements, then the others */
static void use_language(const char *language)
{
    char path[500], id[NAME_SIZE], text[NAME_SIZE];
    int count = 0;
    FILE *file;

    snprintf(path, sizeof(path), "%s/%s.lang", folder, language);
    file = fopen(path, "r");
    CHECK(file != NULL);
    while (file && read_line_after(file, "  id: ELEMENT_", id)) {
        char *name = count < ELEMENT_COUNT ? names[count]
                                           : second_names[count - ELEMENT_COUNT];

        read_line_after(file, "  <dest>", text);
        read_line_after(file, "    *: \"", text);
        strcpy(name, text + (text[0] == '~'));
        count++;
    }
    if (file)
        fclose(file);
    CHECK_NUMBER(count, ELEMENT_COUNT + 3);
    sort_elements();
}

/* The element found first; 0: none */
static int first_found(const char *query)
{
    unsigned char found[ELEMENT_COUNT];

    return search_elements(query, found) ? found[0] : 0;
}

static int listed_at(int index)
{
    unsigned char found[ELEMENT_COUNT];

    CHECK_NUMBER(search_elements("", found), ELEMENT_COUNT);
    return found[index];
}

/* Every element is found first by its own name and by its symbol */
static void check_all(const char *language)
{
    use_language(language);
    for (int number = 1; number <= ELEMENT_COUNT; number++) {
        char symbol[4];

        CHECK_NUMBER(first_found(name_of(number)), number);
        CHECK_NUMBER(first_found(get_fact(number, SYMBOL, symbol,
                                          sizeof(symbol))), number);
    }
}

static void test_english(void)
{
    check_all("english");
    CHECK_NUMBER(first_found("gold"), 79);
    CHECK_NUMBER(first_found("aurum"), 79);
    CHECK_NUMBER(first_found("sulphur"), 16);
    CHECK_NUMBER(first_found("26"), 26);
    CHECK_NUMBER(first_found("xyz"), 0);
    CHECK_NUMBER(listed_at(0), 89);             /* Actinium */
    CHECK_NUMBER(letter_in_list(89), 'a');
}

static void test_german(void)
{
    char text[16];

    check_all("deutsch");
    CHECK_NUMBER(first_found("MOLYBDAN"), 42);
    CHECK_NUMBER(first_found("zäsium"), 55);
    CHECK(also_called(11, text, sizeof(text)) == NULL);     /* Natrium */
}

static void test_russian(void)
{
    check_all("russian");
    CHECK_NUMBER(first_found("железо"), 26);
    CHECK_NUMBER(first_found("ЖЕЛЕЗО"), 26);
    CHECK_NUMBER(first_found("йод"), 53);
    CHECK_NUMBER(first_found("иод"), 53);
    CHECK_NUMBER(first_found("ферм"), 100);
    CHECK_NUMBER(first_found("ород"), 1);       /* within: Водород */
    CHECK_NUMBER(first_found("fe"), 26);
    CHECK_NUMBER(letter_in_list(53), 0x0438);   /* Iodine under I */
}

static void test_arabic(void)
{
    check_all("arabic");
    CHECK_NUMBER(first_found("ذهب"), 79);
    CHECK_NUMBER(first_found("حد"), 26);        /* the start of Hadid */
    CHECK_NUMBER(first_found("أكسجين"), 8);
    CHECK_NUMBER(first_found("اكسجين"), 8);     /* without the Hamza */
    CHECK_NUMBER(first_found("اتريوم"), 39);
    CHECK_NUMBER(letter_in_list(8), letter_in_list(39));
}

static void test_chinese(void)
{
    check_all("chinese-simp");
    CHECK_NUMBER(first_found("金"), 79);
    CHECK_NUMBER(listed_at(0), 89);             /* by symbol: Ac */
    CHECK_NUMBER(letter_in_list(79), 'a');
}

int main(int argc, char **argv)
{
    static const char *const others[] = {
        "espanol", "hebrew", "francais", "italiano", "portugues", "polski",
        "nederlands",
    };

    if (argc < 2)
        return 2;
    folder = argv[1];
    test_english();
    test_german();
    test_russian();
    test_arabic();
    test_chinese();
    for (unsigned i = 0; i < ARRAYLEN(others); i++)
        check_all(others[i]);
    return check_result();
}
