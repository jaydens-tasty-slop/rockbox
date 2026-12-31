/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pgn_text.h"

#define PIECE_MAX       256     /* of a comment, or of a line that is skipped */
#define SPACES_MAX      1024    /* skipped for one token */
#define TAG_MAX         2048
#define NAME_MAX        64

/* ---- Characters ---- */

static bool is_newline(int c)
{
    return c == '\n' || c == '\r';
}

/* A zero, too: some files end in a row of them */
static bool is_space(int c)
{
    return (c >= 0 && c <= ' ') || c == ',';
}

static bool is_digit(int c)
{
    return c >= '0' && c <= '9';
}

static bool is_name(int c)
{
    return is_digit(c) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
           || c == '_';
}

static bool is_continuation(int c)
{
    return c >= 0x80 && c < 0xC0;
}

static bool ends_word(int c)
{
    static const char stops[] = "{}()[];$!?*";

    if (c < 0 || is_space(c))
        return true;
    for (int i = 0; stops[i]; i++)
        if (c == stops[i])
            return true;
    return false;
}

/* ---- Looking ahead ---- */

static uint32_t after_blanks(struct text_file *text, uint32_t at)
{
    for (int i = 0; i < NAME_MAX; i++, at++)
        if (text_byte(text, at) != ' ' && text_byte(text, at) != '\t')
            break;
    return at;
}

/* A comment that is never closed would take the games after it along */
static bool is_next_game(struct text_file *text, uint32_t at)
{
    return text_follows(text, at, "[Event \"") && text_is_line_start(text, at);
}

/* ---- Tags ---- */

/* [ name " : returns the offset of the value, 0 if it is no tag */
static uint32_t read_tag_name(struct text_file *text, uint32_t at,
                              struct pgn_token *token)
{
    int length = 0;

    at = after_blanks(text, at + 1);
    for (; length < NAME_MAX && is_name(text_byte(text, at)); length++, at++)
        if (length < PGN_WORD_SIZE - 1)
        {
            token->word[length] = text_byte(text, at);
            token->word[length + 1] = '\0';
        }
    at = after_blanks(text, at);
    return length > 0 && text_byte(text, at) == '"' ? at + 1 : 0;
}

/* The value ends at a quote with a ] behind it: some files have quotes inside
 * that are not escaped. It never goes on to the next line. */
static void read_tag(struct pgn_lexer *lexer, struct pgn_token *token,
                     uint32_t value)
{
    struct text_file *text = lexer->text;
    uint32_t at = value, last_quote = 0;

    token->type = PGN_TAG;
    token->text = value;
    for (; at - value < TAG_MAX; at++)
    {
        int c = text_byte(text, at), next = text_byte(text, at + 1);

        if (c < 0 || is_newline(c))
            break;
        if (c == '\\' && (next == '"' || next == '\\'))
            at++;
        else if (c == '"')
        {
            uint32_t bracket = after_blanks(text, at + 1);

            last_quote = at;
            if (text_byte(text, bracket) == ']')
            {
                token->length = at - value;
                lexer->at = bracket + 1;
                return;
            }
        }
    }
    token->length = (last_quote ? last_quote : at) - value;
    lexer->at = at;
    lexer->inside = '%';        /* what is left of the line */
}

static void read_bracket(struct pgn_lexer *lexer, struct pgn_token *token)
{
    uint32_t value = read_tag_name(lexer->text, lexer->at, token);

    if (value)
        read_tag(lexer, token, value);
    else if (text_is_line_start(lexer->text, lexer->at))
        lexer->inside = '%';    /* a tag that isn't one */
    else
        lexer->at++;
}

/* ---- Comments and skipped lines ---- */

static void read_piece(struct pgn_lexer *lexer, struct pgn_token *token)
{
    struct text_file *text = lexer->text;
    uint32_t start = lexer->at, at = start;
    bool in_braces = lexer->inside == '{';

    token->type = lexer->inside == '%' ? PGN_NOTHING : PGN_COMMENT;
    token->start = lexer->comment_start;
    token->text = start;
    for (;; at++)
    {
        int c = text_byte(text, at);
        bool ends = in_braces ? c == '}' || (c == '[' && is_next_game(text, at))
                              : is_newline(c);

        if (c < 0 || ends)
        {
            lexer->inside = 0;
            break;
        }
        /* not in the middle of a character */
        if (at - start >= PIECE_MAX
            && (!is_continuation(c) || at - start >= PIECE_MAX + 4))
            break;
    }
    token->length = at - start;
    lexer->at = text_byte(text, at) == '}' && in_braces ? at + 1 : at;
}

/* ---- Movetext ---- */

static bool read_result(struct pgn_lexer *lexer, struct pgn_token *token)
{
    static const struct { const char *text; int length, result; } results[] = {
        { "1-0", 3, PGN_WHITE_WON }, { "0-1", 3, PGN_BLACK_WON },
        { "1/2-1/2", 7, PGN_DRAW }, { "1/2", 3, PGN_DRAW },
        { "*", 1, PGN_UNKNOWN },
    };

    for (unsigned i = 0; i < sizeof(results) / sizeof(results[0]); i++)
    {
        uint32_t end = lexer->at + results[i].length;

        if (!text_follows(lexer->text, lexer->at, results[i].text)
            || (results[i].length > 1 && !ends_word(text_byte(lexer->text, end))))
            continue;
        token->type = PGN_RESULT;
        token->number = results[i].result;
        lexer->at = end;
        return true;
    }
    return false;
}

static int read_digits(struct pgn_lexer *lexer)
{
    int number = 0;

    for (int i = 0; i < NAME_MAX && is_digit(text_byte(lexer->text, lexer->at));
         i++, lexer->at++)
        if (number < 100000)
            number = number * 10 + text_byte(lexer->text, lexer->at) - '0';
    return number;
}

static void read_number(struct pgn_lexer *lexer, struct pgn_token *token)
{
    token->type = PGN_NUMBER;
    token->number = read_digits(lexer);
    token->has_dot = text_byte(lexer->text, lexer->at) == '.';
}

/* "!?" and its like have numbers as marks ($1 to $6) */
static void read_mark(struct pgn_lexer *lexer, struct pgn_token *token)
{
    static const char *const marks[] = { "!!", "??", "!?", "?!", "!", "?" };
    static const uint8_t numbers[] = { 3, 4, 5, 6, 1, 2 };

    token->type = PGN_MARK;
    if (text_byte(lexer->text, lexer->at) == '$')
    {
        lexer->at++;
        token->number = read_digits(lexer);
        return;
    }
    for (int i = 0; i < 6; i++)
        if (text_follows(lexer->text, lexer->at, marks[i]))
        {
            token->number = numbers[i];
            lexer->at += i < 4 ? 2 : 1;
            return;
        }
}

/* Without letters or digits it says something about the position, as += does */
static void read_word(struct pgn_lexer *lexer, struct pgn_token *token)
{
    int length = 0;
    bool has_letters = false;

    for (int i = 0; i < PIECE_MAX; i++, lexer->at++)
    {
        int c = text_byte(lexer->text, lexer->at);

        if (ends_word(c))
            break;
        has_letters = has_letters || is_name(c) || c >= 0x80;
        if (length < PGN_WORD_SIZE - 1)
            token->word[length++] = c;
    }
    while (length > 0 && token->word[length - 1] == '.')
        length--;
    token->word[length] = '\0';
    if (has_letters && !text_same(token->word, "e.p")
        && !text_same(token->word, "ep"))
        token->type = PGN_WORD;
}

static void read_movetext(struct pgn_lexer *lexer, struct pgn_token *token,
                          int c)
{
    static const char ellipsis[] = "\xE2\x80\xA6";
    /* castling with zeros is a word */
    bool is_castling = text_follows(lexer->text, lexer->at, "0-0");

    if (read_result(lexer, token))
        return;
    if (c == '!' || c == '?' || c == '$')
        read_mark(lexer, token);
    else if (is_digit(c) && !is_castling)
        read_number(lexer, token);
    else if (c == '.' || c == ']' || c == '}')
        lexer->at++;
    else if (text_follows(lexer->text, lexer->at, ellipsis))
        lexer->at += 3;
    else
        read_word(lexer, token);
}

/* ---- */

void pgn_lexer_start(struct pgn_lexer *lexer, struct text_file *text,
                     uint32_t offset)
{
    lexer->text = text;
    lexer->at = offset ? offset : text_first(text);
    lexer->inside = 0;
    lexer->comment_start = 0;
}

static void begin_inside(struct pgn_lexer *lexer, char what)
{
    lexer->comment_start = lexer->at++;
    lexer->inside = what;
}

void pgn_next(struct pgn_lexer *lexer, struct pgn_token *token)
{
    int c, spaces = 0;

    token->type = PGN_NOTHING;
    token->word[0] = '\0';
    token->length = token->number = 0;
    if (!lexer->inside)
        while (spaces < SPACES_MAX && is_space(text_byte(lexer->text, lexer->at)))
            lexer->at++, spaces++;
    token->start = lexer->at;
    c = text_byte(lexer->text, lexer->at);
    if (c < 0)
    {
        token->type = PGN_END;
        return;
    }
    if (!lexer->inside && (c == '{' || c == ';'
                           || (c == '%' && text_is_line_start(lexer->text, lexer->at))))
        begin_inside(lexer, c);
    if (lexer->inside)
        read_piece(lexer, token);
    else if (c == '[')
        read_bracket(lexer, token);
    else if (c == '(' || c == ')')
    {
        token->type = c == '(' ? PGN_OPEN : PGN_CLOSE;
        lexer->at++;
    }
    else if (!is_space(c))
        read_movetext(lexer, token, c);
}
