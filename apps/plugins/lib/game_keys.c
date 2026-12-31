/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 jaydens-tasty-slop
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "game_keys.h"
#include "key_words.h"

static const struct game_rule *find_rule(const struct game_rule *rule,
                                         unsigned keys)
{
    while (rule->keys && rule->keys != keys)
        rule++;
    return rule->keys ? rule : NULL;
}

unsigned game_center(const struct game_buttons *game)
{
    const unsigned ab = game->a | game->b;
    const struct game_rule *rule;

    for (rule = game->rules; rule->keys; rule++) {
        if (!(rule->keys & BUTTON_SELECT) || !rule->out)
            continue;
        if ((rule->out & ab) == ab)
            return ab;
        if (!(rule->out & ab))
            return rule->out;
    }
    rule = find_rule(game->rules, BUTTON_SELECT);
    if (!rule)
        rule = find_rule(game->rules, GAME_RULE_TAP);
    return rule ? rule->out : game->a;
}

/* ---- the keys' names in a game's text ---- */

static const struct game_buttons *named;

void game_key_names(const struct game_buttons *game)
{
    named = game;
}

static const char pause_key[] = "Hold Center";

/* The key that does what KEYS did, NULL: none alone */
static const char *key_name(unsigned keys)
{
    const struct game_rule *rule;
    unsigned center;

    if (keys == (BUTTON_SELECT | BUTTON_UP))
        return pause_key;
    if (!named)
        return keys == BUTTON_SELECT ? "Menu" : NULL;
    rule = find_rule(named->rules, keys);
    if (!rule)
        return NULL;
    if (rule->out == named->a)
        return "Menu";
    if (rule->out == named->b)
        return "Back";
    center = game_center(named);
    return center != named->a && center != named->b &&
           (rule->out & center) == center ? "Center" : NULL;
}

static bool is_letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/* The length of WORD at S, 0: something else is there */
static size_t word_at(const char *s, const char *word)
{
    size_t n = rb->strlen(word);

    return rb->strncasecmp(s, word, n) || is_letter(s[n]) ? 0 : n;
}

static size_t direction_at(const char *s, unsigned *key)
{
    static const struct { const char *word; unsigned key; } words[] = {
        { "up", BUTTON_UP }, { "down", BUTTON_DOWN }, { "dn", BUTTON_DOWN },
        { "left", BUTTON_LEFT }, { "lt", BUTTON_LEFT },
        { "right", BUTTON_RIGHT },
    };

    for (size_t i = 0; i < ARRAYLEN(words); i++) {
        size_t n = word_at(s, words[i].word);
        if (n) {
            *key = words[i].key;
            return n;
        }
    }
    return 0;
}

/* The directions held with Select at S ("+Down", " + Left/Right") and the
 * key that does it for all of them; 0: none, or no such key */
static size_t chord_at(const char *s, const char **name)
{
    const char *p = s;
    const char *all = NULL;
    unsigned key;

    while (*p == ' ')
        p++;
    if (*p == '+') {
        p++;
        while (*p == ' ')
            p++;
    } else if (p != s || rb->strncmp(p, "Dn", 2)) {     /* "SelDn" */
        return 0;
    }
    for (;;) {
        size_t n = direction_at(p, &key);
        const char *one = n ? key_name(BUTTON_SELECT | key) : NULL;

        if (!one || (all && rb->strcmp(all, one)))
            return 0;
        all = one;
        p += n;
        if (*p != '/')
            break;
        p++;
    }
    *name = all;
    return p - s;
}

static bool after_hold(const char *text, const char *s)
{
    return s - text >= 5 && word_at(s - 5, "hold");
}

/* Select alone at S, after TEXT's words so far */
static const char *select_name(const char *text, const char *s, size_t len)
{
    const char *name = NULL;

    if (after_hold(text, s) || !rb->strncmp(s + len, " (hold", 6))
        name = key_name(BUTTON_SELECT | GAME_RULE_LONG);
    if (!name)
        name = key_name(BUTTON_SELECT);
    if (!name)
        name = key_name(GAME_RULE_TAP);
    return name ? name : "Menu";
}

static size_t select_at(const char *text, const char *s, const char **name)
{
    static const char *const words[] = { "SELECT", "Select", "SEL", "Sel" };
    size_t n = 0, chord;

    if (s != text && is_letter(s[-1]))
        return 0;
    if ((n = word_at(s, "Up + Center")) || (n = word_at(s, "Up+Select"))) {
        *name = after_hold(text, s) ? pause_key + 5 : pause_key;
        return n;
    }
    for (size_t i = 0; i < ARRAYLEN(words) && !n; i++)
        if (!rb->strncmp(s, words[i], rb->strlen(words[i])))
            n = rb->strlen(words[i]);
    if (!n)
        return 0;
    chord = chord_at(s + n, name);
    if (chord) {
        if (*name == pause_key && after_hold(text, s))
            *name += 5;
        return n + chord;
    }
    if (is_letter(s[n]))
        return 0;
    *name = select_name(text, s, n);
    return n;
}

/* The line from LINE to END made to fit COLUMNS, its new end: with single
 * spaces between its parts, else broken between two parts, else anywhere */
static char *fit_line(char *line, char *end, int columns)
{
    char *gap = NULL, *space = NULL, *last;
    int spare = 0;

    for (char *p = line; p < end; p++) {
        if (*p != ' ')
            continue;
        if (p[1] == ' ')
            spare++;
        if (p - line <= columns &&      /* not "Hold" from its key */
            (p - line < 4 || rb->strncmp(p - 4, "Hold", 4))) {
            space = p;
            if (p[1] == ' ')
                gap = p;
        }
    }
    if (end - line - spare <= columns) {
        for (last = end; last > line; last--)
            if (last[-1] == ' ' && last[0] == ' ')
                rb->memmove(last, last + 1, rb->strlen(last));
        return end - spare;
    }
    if (gap) {
        rb->memmove(gap, gap + 1, rb->strlen(gap));
        space = gap;
    }
    if (!space)
        return end;
    *space = '|';
    return space;
}

const char *game_hint(const char *hint, char *buf, size_t size)
{
    const int columns = (LCD_WIDTH - 2) / 6;    /* FONT_SYSFIXED */
    const char *words = hint ? menu_key_words(hint, buf, size) : "";
    char *line, *end;

    if (words != buf)
        rb->strlcpy(buf, words, size);
    for (line = buf; *line; line = *end ? end + 1 : end) {
        for (end = line; *end && *end != '|' && *end != '\n'; end++) { }
        if (end - line > columns)
            end = fit_line(line, end, columns);
    }
    return buf;
}

const char *menu_key_words(const char *text, char *buf, size_t size)
{
    size_t pos = 0;
    bool changed = false;

    for (const char *s = text; *s; ) {
        const char *from = s;
        size_t n = select_at(text, s, &from);
        size_t len = n ? rb->strlen(from) : 1;

        if (pos + len >= size)
            return text;
        rb->memcpy(buf + pos, from, len);
        pos += len;
        s += n ? n : 1;
        changed |= n != 0;
    }
    if (!changed)
        return text;
    buf[pos] = '\0';
    return buf;
}
