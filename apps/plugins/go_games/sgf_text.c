/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sgf_text.h"

#define PIECE_MAX       256     /* of a value */
#define SPACES_MAX      1024    /* skipped for one token */
#define NAME_MAX        64

static bool is_space(int c)
{
    return c >= 0 && c <= ' ';
}

static bool is_capital(int c)
{
    return c >= 'A' && c <= 'Z';
}

static bool is_letter(int c)
{
    return is_capital(c) || (c >= 'a' && c <= 'z');
}

static uint32_t after_spaces(struct text_file *text, uint32_t at, int most)
{
    for (; most > 0 && is_space(text_byte(text, at)); most--)
        at++;
    return at;
}

/* ---- Where a game begins ---- */

/* The node's offset, or 0 */
static uint32_t opened_node(struct text_file *text, uint32_t at)
{
    if (text_byte(text, at) != '(')
        return 0;
    at = after_spaces(text, at + 1, NAME_MAX);
    return text_byte(text, at) == ';' ? at : 0;
}

bool sgf_opens(struct text_file *text, uint32_t at)
{
    return opened_node(text, at) != 0;
}

/* A bracket that is never closed would take the games after it along. These
 * properties begin a game, and never a variation. */
static bool is_next_game(struct text_file *text, uint32_t at)
{
    uint32_t node;

    if (text_byte(text, at) != '(' || !text_is_line_start(text, at))
        return false;
    node = opened_node(text, at);
    if (!node)
        return false;
    node = after_spaces(text, node + 1, NAME_MAX);
    return text_follows(text, node, "GM[") || text_follows(text, node, "FF[");
}

/* ---- Tokens ---- */

/* Older files write names out: "White" is W */
static void read_name(struct sgf_lexer *lexer)
{
    int length = 0, c;

    for (int i = 0; i < NAME_MAX; i++, lexer->at++)
    {
        c = text_byte(lexer->text, lexer->at);
        if (!is_letter(c))
            break;
        if (is_capital(c) && length < (int)sizeof(lexer->name) - 1)
            lexer->name[length++] = c;
    }
    lexer->name[length] = '\0';
    lexer->number = 0;
}

static void read_piece(struct sgf_lexer *lexer, struct sgf_token *token)
{
    struct text_file *text = lexer->text;
    uint32_t start = lexer->at, at = start;

    token->type = SGF_VALUE;
    token->text = start;
    token->number = lexer->number;
    for (int i = 0; i < 4; i++)
        token->name[i] = lexer->name[i];
    for (;; at++)
    {
        int c = text_byte(text, at);

        if (c < 0 || c == ']' || is_next_game(text, at))
        {
            lexer->in_value = false;
            lexer->number++;
            token->ends = true;
            break;
        }
        /* neither in the middle of a character nor behind a \ */
        if (at - start >= PIECE_MAX && (c < 0x80 || c >= 0xC0
                                        || at - start >= PIECE_MAX + 4))
            break;
        if (c == '\\')
            at++;
    }
    /* the \ may have been the last */
    if (at > text->size)
        at = text->size;
    token->length = at - start;
    lexer->at = text_byte(text, at) == ']' && token->ends ? at + 1 : at;
}

void sgf_lexer_start(struct sgf_lexer *lexer, struct text_file *text,
                     uint32_t offset)
{
    *lexer = (struct sgf_lexer) { .text = text, .at = offset };
}

void sgf_next(struct sgf_lexer *lexer, struct sgf_token *token)
{
    int c;

    *token = (struct sgf_token) { .type = SGF_NOTHING };
    if (!lexer->in_value)
        lexer->at = after_spaces(lexer->text, lexer->at, SPACES_MAX);
    token->start = lexer->at;
    if (lexer->in_value)
    {
        read_piece(lexer, token);
        return;
    }
    c = text_byte(lexer->text, lexer->at);
    if (is_letter(c))
    {
        read_name(lexer);
        return;
    }
    if (c == '(')
        token->is_game = is_next_game(lexer->text, lexer->at);
    if (c >= 0)
        lexer->at++;
    if (c < 0)
        token->type = SGF_END;
    else if (c == '(')
        token->type = SGF_OPEN;
    else if (c == ')')
        token->type = SGF_CLOSE;
    else if (c == ';')
        token->type = SGF_NODE;
    else if (c == '[')
    {
        lexer->in_value = true;
        read_piece(lexer, token);
        token->begins = true;
    }
    if (c == '(' || c == ')' || c == ';')
        lexer->name[0] = '\0';
}
