#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Do apps that use the plugin UI library draw only with it?

  tools/ui_draw_check.py BUILD [--jobs N]

BUILD: the configured build folder of a player with HAVE_LCD_PALETTE, with its
lang.h made ("make lang_enum.h" is enough). There a screen's draw() makes a
strip in memory, which then covers whatever the core drew (lib/ui/README.md,
"Few colours"): rb->lcd_putsxy() and the like never show. This follows each
app's draw functions through the functions that they name, over all of the
app's files, as the preprocessor leaves them, and lists the core's drawing that
it finds, with the way there.

A file that doesn't get through the preprocessor counts as a fault too.
A function that draws past the strips on purpose has the words
"draws past the strips" in the comment before it, and why.
"""
import argparse
import collections
import concurrent.futures
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PLUGINS = ROOT / "apps/plugins"
LIBRARY = PLUGINS / "lib"

# What puts pixels in the framebuffer. Its settings (lcd_set_...) and sending
# it to the LCD (lcd_update...) do no harm.
CORE_DRAWING = re.compile(
    r"rb\s*->\s*(?:lcd_(?:clear_display|clear_viewport|puts\w*|draw\w+|fill\w+|"
    r"hline|vline|\w*bitmap\w*|bmp\w*|blit\w*|gradient\w*|scroll_\w+)|"
    r"screen_clear_area)\b|"
    r"\b(?:mylcd|xlcd)_(?!set|get|update|init)\w+")
NOT_FOLLOWED = {"main", "plugin_start"}
DRAW_FIELD = re.compile(r"\.\s*draw\w*\s*=\s*&?\s*(\w+)")
DRAW_ONCE = re.compile(r"\bui_draw_once\s*\([^;]*?,\s*(\w+)\s*\)\s*;")
ALLOWED = "draws past the strips"
LINE_MARKER = re.compile(r'^# (\d+) "([^"]*)"')
STRING = re.compile(r'"(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\'')
FUNCTION = re.compile(r"\b(\w+)\s*\((?:[^()]|\([^()]*\))*\)\s*"
                      r"(?:__attribute__\s*\(\(.*?\)\)\s*)*$", re.S)

Function = collections.namedtuple("Function", "name file line body")


def make_variable(makefile, name):
    match = re.search(rf"^export {name}\s*=(.*)$", makefile, re.M)
    return match.group(1).split() if match else []


def compiler_command(build):
    """As the plugins are compiled (tools/root.make, plugins.make)"""
    makefile = (build / "Makefile").read_text()
    includes = ["firmware", "firmware/export", "firmware/drivers",
                "firmware/include", "firmware/kernel/include",
                "firmware/libc/include", "apps", "apps/gui",
                "apps/recorder", "apps/radio", "apps/plugins",
                "apps/plugins/lib", "lib/rbcodec", "lib/rbcodec/codecs",
                "lib/rbcodec/dsp", "lib/rbcodec/metadata", "lib/fixedpoint",
                "lib/skin_parser", "lib/tlsf/src"]
    target = [f"-I{ROOT}/firmware{part.split(')', 1)[1]}"
              for part in make_variable(makefile, "TARGET_INC")]
    model = make_variable(makefile, "MODELNAME")[0]
    return (make_variable(makefile, "CC") + [f"-I{build}", f"-I{build}/lang"] +
            target + [f"-I{ROOT}/{folder}" for folder in includes] +
            ["-DROCKBOX", "-DPLUGIN", f'-DTARGET_NAME="{model}"'] +
            make_variable(makefile, "TARGET") +
            ["-DMEMORYSIZE=" + make_variable(makefile, "MEMORYSIZE")[0],
             "-DTARGET_ID=" + make_variable(makefile, "TARGET_ID")[0]] +
            [option for option in make_variable(makefile, "GCCOPTS")
             if not option.startswith("-W")])


def has_palette(command):
    macros = subprocess.run([*command, "-dM", "-E", "-include", "config.h",
                             "-x", "c", "/dev/null"],
                            capture_output=True, text=True, check=True).stdout
    return "#define HAVE_LCD_PALETTE" in macros


def own_lines(preprocessed, folder):
    """The lines of the app's own files: (file, line number, text)"""
    name, number = "", 0
    for line in preprocessed.splitlines():
        marker = LINE_MARKER.match(line)
        if marker:
            number, name = int(marker.group(1)), marker.group(2)
            continue
        if name.startswith(str(folder)):
            yield name, number, line
        number += 1


def functions_of(lines):
    """The functions, and what is outside them (tables, declarations)"""
    functions, outside = [], []
    head, body, depth = [], [], 0
    for file, number, line in lines:
        for piece in re.split(r"([{};])", STRING.sub('""', line) + "\n"):
            if piece == "{" and depth == 0:
                start = number
            depth += (piece == "{") - (piece == "}")
            is_inside = depth > 0 or piece == "}"
            (body if is_inside else head).append(piece)
            if depth > 0 or piece not in ("}", ";"):
                continue
            # a function, a table or a declaration ends here
            name = FUNCTION.search("".join(head).strip())
            if body and name:
                functions.append(Function(name.group(1), file, start,
                                          "".join(body)))
            else:
                outside += head + body
            if piece == ";" or name:
                head = []
            body = []
    return functions, "".join(outside)


def is_allowed(function):
    """Is the exception in the comment right before the function?"""
    lines = pathlib.Path(function.file).read_text(errors="replace").splitlines()
    before = []
    for line in reversed(lines[:function.line - 1]):
        if line.startswith(("}", "#")) or line.endswith(";"):
            break
        before.insert(0, line.strip(" /*"))
    return ALLOWED in " ".join(before)


def walk(functions, roots):
    """What the draw functions reach, and the way there"""
    problems, seen = [], set(NOT_FOLLOWED)
    waiting = [(name, (name,)) for name in sorted(roots)]
    while waiting:
        name, way = waiting.pop(0)
        if name in seen:
            continue
        seen.add(name)
        for function in functions[name]:
            if is_allowed(function):
                continue
            calls = {call.replace(" ", "")
                     for call in CORE_DRAWING.findall(function.body)}
            if calls:
                problems.append((function, way, sorted(calls)))
            waiting += [(word, way + (word,))
                        for word in sorted(set(re.findall(r"\w+", function.body)))
                        if word in functions]
    return problems


def preprocess(app, source, command, options=()):
    folders = [app, *(f for f in sorted(app.rglob("*")) if f.is_dir())] \
        if app.is_dir() else []
    makefiles = "".join(file.read_text() for file in app.glob("*.make"))
    switches = re.findall(r"\s(-D\w+(?:=\w+)?)(?=\s)", makefiles)
    for name in re.findall(r"-include[\s\\]+\S*/([\w.]+\.h)", makefiles):
        switches += ["-include", name]
    return subprocess.run([*command, *switches, f"-I{source.parent}",
                           *(f"-I{folder}" for folder in folders), "-E",
                           *options, source], capture_output=True, text=True)


def for_this_player(app, sources, command):
    """The app's sources, without those that its SOURCES leaves out"""
    lists = sorted(app.rglob("SOURCES*")) if app.is_dir() else []
    listed = set()
    for file in lists:
        text = preprocess(app, file, command,
                          ["-P", "-x", "c", "-include", "config.h"]).stdout
        listed.update((file.parent / name).resolve()
                      for name in re.findall(r"[\w./+-]+\.c\b", text))
    folders = {file.parent for file in lists}
    return [source for source in sources
            if source in listed or not folders & set(source.parents)]


def check_app(app, sources, command):
    """What it draws past the strips, and the files that can't be read"""
    unread = []
    functions, roots = collections.defaultdict(list), set()
    for source in for_this_player(app, sources, command):
        done = preprocess(app, source, command)
        if done.returncode:
            errors = re.findall(r"error: (.*)", done.stderr)
            unread.append(f"{source.relative_to(ROOT)}: not checked: "
                          f"{' '.join(errors[:1])}")
            continue
        found, outside = functions_of(own_lines(done.stdout, app))
        for function in found:
            functions[function.name].append(function)
        for text in [outside] + [function.body for function in found]:
            roots.update(DRAW_FIELD.findall(text), DRAW_ONCE.findall(text))
    return walk(functions, roots), unread


def apps_with_library():
    """Each app's folder, or its one file in apps/plugins, and its sources"""
    apps = collections.defaultdict(list)
    for source in sorted(PLUGINS.rglob("*.c")):
        if LIBRARY not in source.parents and "tests" not in source.parts:
            top = PLUGINS / source.relative_to(PLUGINS).parts[0]
            apps[top].append(source)
    for app, sources in apps.items():
        headers = app.rglob("*.h") if app.is_dir() else []
        if any("lib/ui/" in file.read_text(errors="replace")
               for file in [*sources, *headers]):
            yield app, sources


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("build", type=pathlib.Path)
    parser.add_argument("--jobs", type=int, default=4)
    arguments = parser.parse_args()

    command = compiler_command(arguments.build.resolve())
    if not has_palette(command):
        sys.exit("that player has no palette: nothing to check")
    apps = list(apps_with_library())
    with concurrent.futures.ThreadPoolExecutor(arguments.jobs) as pool:
        results = list(pool.map(lambda app: check_app(*app, command), apps))
    found = [problem for problems, _ in results for problem in problems]
    unread = [line for _, lines in results for line in lines]
    for function, way, calls in found:
        path = pathlib.Path(function.file).relative_to(ROOT)
        print(f"{path}:{function.line}: {', '.join(calls)}\n"
              f"    {' > '.join(way)}")
    print(*unread, sep="\n", end="\n" if unread else "")
    print(f"{len(apps)} apps, {len(found)} functions draw where a strip hides it")
    sys.exit(bool(found or unread))


if __name__ == "__main__":
    main()
