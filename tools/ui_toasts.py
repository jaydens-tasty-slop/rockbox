# SPDX-License-Identifier: GPL-2.0-or-later
"""Which texts can a plugin give to ui_toast()? Read from its C, for
lang_missing.py --check.

A text is found in the call itself, and through what the call names: a variable
of the function, a table, a macro, another function's result, and a parameter,
back to the calls.
"""
import re
from collections import namedtuple

Function = namedtuple("Function", "source type name parameters body")
# id: a text that it can show; None if none was found
Toast = namedtuple("Toast", "source function id")

# The library's: what they are given says which text it is
GIVES_TEXT = {"ui_tr", "ui_plural"}


def without_comments(code):
    """And without what is in strings, so that no word is found there"""
    code = re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"',
                  lambda found: '""' if found[0][0] == '"' else " ",
                  code, flags=re.S)
    return code.replace("\\\n", " ")


def closing(code, start):
    """Where the bracket at `start` is closed"""
    depth = 0
    for place in range(start, len(code)):
        depth += (code[place] in "([{") - (code[place] in ")]}")
        if depth == 0:
            return place
    return len(code)


def split_arguments(code):
    parts, depth = [""], 0
    for sign in code:
        depth += (sign in "([{") - (sign in ")]}")
        if sign == "," and depth == 0:
            parts.append("")
        else:
            parts[-1] += sign
    return [part.strip() for part in parts]


def calls_of(name, code):
    """The arguments of each call"""
    for found in re.finditer(rf"\b{name}\s*\(", code):
        start = found.end()
        yield split_arguments(code[start:closing(code, start - 1)])


def functions_in(source, code):
    for found in re.finditer(r"(?m)^(\w[\w \t*]*?)\b(\w+)\(([^;{}]*?)\)\s*\{",
                             code):
        parameters = tuple(
            re.sub(r"\[.*?\]", "", part).split()[-1].strip("*)")
            for part in split_arguments(found[3]) if part)
        body = code[found.end():code.find("\n}", found.end())]
        yield Function(source, found[1], found[2], parameters, body)


class Plugin:
    def __init__(self, sources, texts):
        """`texts`: the ids there are, and those that ui_plural() takes"""
        self.texts = texts
        self.code = {path: without_comments(path.read_text("utf-8", "replace"))
                     for path in sources}
        self.functions = [function for path, code in self.code.items()
                          for function in functions_in(path, code)
                          ] if self.has_toasts() else []

    def has_toasts(self):
        return any("ui_toast" in code for code in self.code.values())

    def toasts(self):
        for function in self.functions:
            for name in ("ui_toast", "ui_toast_long"):
                for arguments in calls_of(name, function.body):
                    if arguments[0] == '""':
                        continue            # English in the C, on purpose
                    ids = self.texts_of(arguments[0], function, set())
                    for text in ids or [None]:
                        yield Toast(function.source, function.name, text)

    def texts_of(self, code, function, seen):
        """The ids in `code` and behind its names; `seen` has those looked at"""
        # the condition before a "?" and what is in [] choose a text, no more
        code = re.sub(r"[^?:,(]*(\([^()]*\)[^?:,(]*)*\?|\[[^][]*\]", "", code)
        found = set()
        for word in set(re.findall(r"\b[A-Za-z_]\w*", code)) - GIVES_TEXT:
            if word in self.texts:
                found.add(word)
            elif (word, function) not in seen:
                seen.add((word, function))
                for origin, where in self.origins(word, function):
                    found |= self.texts_of(origin, where, seen)
        return found

    def origins(self, word, function):
        """(code, the function it is in): what gives the word its value"""
        body = function.body
        for value in re.findall(rf"\b{word}\s*=([^=;][^;]*);", body):
            yield value, function
        # snprintf(word, ...), ui_format(app.word, ...)
        for call in re.finditer(rf"\b\w+(\()(\w+\.|\w+->)*{word},", body):
            yield body[call.end():closing(body, call.start(1))], function
        table = re.search(rf"\b{word}(?:\[[^]]*\])+\s*=\s*\{{([^;]*)\}};",
                          self.code[function.source])
        if table:
            yield table[1], function
        for code in self.code.values():
            for value in re.findall(rf"(?m)^\s*#\s*define\s+{word}\b(.*)", code):
                yield value, function
        for other in self.functions:
            if other.name == word and "bool" not in other.type:
                for value in re.findall(r"\breturn\b([^;]*);", other.body):
                    yield value, other
            if word in function.parameters:
                place = function.parameters.index(word)
                for arguments in calls_of(function.name, other.body):
                    if place < len(arguments):
                        yield arguments[place], other
