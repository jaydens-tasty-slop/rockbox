#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Which English texts have no translation?

  tools/lang_missing.py [BASE]    those new or changed since BASE (master)
  tools/lang_missing.py --all     every one
  tools/lang_missing.py --check   every one, and fails if there is any

The core's texts and the plugins', in every language of apps/lang (the plugins'
without WITHOUT_FONT below). A language keeps the English text it was translated
from: another one there, or none for one of the players, and the text counts as
missing. So does one whose %s or {1} are not those of the English, as the build
leaves it out, and a plugin that has no files of texts and isn't in
ENGLISH_ONLY below.
--check also fails for a text that is too long for ui_toast(), if the plugin's C
gives it to that: its end would be cut.
Texts that are only spoken don't count, and a string that is left in the C of a
plugin with such files isn't seen.
"""
import argparse
import pathlib
import re
import subprocess
import sys
from collections import defaultdict

import ui_toasts

ROOT = pathlib.Path(__file__).resolve().parent.parent
PLUGINS = ROOT / "apps/plugins"

# The forms that a rule in plugin_texts.pl's RULE_OF tells apart, beside _OTHER
# (lib/ui/ui_plural.c). A language not there has _ONE.
FORMS = {
    "other": "", "one_until_1": "ONE", "east_slavic": "ONE FEW MANY",
    "polish": "ONE FEW MANY", "czech": "ONE FEW", "slovenian": "ONE TWO FEW",
    "lithuanian": "ONE FEW", "latvian": "ONE MANY", "romanian": "ONE FEW",
    "arabic": "ONE TWO FEW MANY", "hebrew": "ONE TWO", "icelandic": "ONE",
    "tagalog": "ONE",
}

PLURAL_FORM = re.compile("_(ONE|TWO|FEW|MANY|OTHER)$")

# Plugins without files of texts, each with the reason. A name here that has
# such files by now, or is gone, is a fault too.
ENGLISH_ONLY = {
    "ours, not translated yet": """
        rockgpt terrario videoplayer""",
    "only in simulators": """
        ui_gallery""",
    "games and demos of others: the texts are their makers'": """
        anarch arduboy ardurogue celeste cgl flipper gamebuino pokitto
        prizmracing rumblo saf tanks xrick""",
    "Rockbox's own, in English there too": """
        alarmclock amaze announce_status battery_bench blackjack boomshine
        bounce brickmania calculator calendar chessbox chessclock chip8 chopper
        clix clock countdown_timer credits crypt_firmware cube cue_playlist
        dart_scorer db_folder_select demystify dice dict disktidy doom duke3d
        fft file_picker fire fireworks fractals goban h264_player invadrox
        iriver_flash iriverify keyremap lamp lastfm_scrobbler
        lastfm_scrobbler_viewer logo lrcplayer lua lua_scripts main_menu_config
        matrix maze md5sum metronome midi mikmod mosaique mp3_encoder mpegplayer
        multiboot_select open_plugins oscilloscope otp pacbox pdbox
        picross pictureflow pitch_detector pitch_screen
        pixel-painter plasma playing_time pong properties quake
        random_folder_advance_config rb_info remote_control resistor
        robotfindskitten rockblox rockboy rocklife sdl search settings_dumper
        shopper shortcuts snake snake2 snow solitaire sort spacerocks speedread
        spout starfield stats stopwatch superdom tagcache test_boost test_codec
        test_core_jpeg test_cyc test_disk test_fps test_gfx test_grey
        test_greylib_bitmap_scale test_kbd test_mem test_mem_jpeg test_resize
        test_sampr test_scanrate test_touchscreen test_usb test_viewports
        text_viewer theme_remove vbrfix view_text vu_meter wav2wv wavview
        windows_lnk wolf3d wormlet xobox xworld zxbox""",
}
# In English until a player's config has the define
ENGLISH_UNTIL = {
    "camera": "HAVE_CAMERA",
}
# Has files, but not for everything
ENGLISH_IN_PART = {
    "puzzles": "the Quick Help is the original's",
}
# Toasts whose text is in no file of texts: "source: function()"
TOASTS_OF_ANOTHER_TEXT = {
    "filetools/find_files.c: choose_place()": "a playlist's name",
    "puzzles/touch/game_menu.c: solve()": "a game's message, word by word",
}
# What a number or a name in a toast is taken to need. More happens, and then
# the end is cut
NUMBER_BYTES = 5
NAME_BYTES = 12

# Languages whose letters are in none of the players' fonts
WITHOUT_FONT = {"hindi"}


def section(phrase, name):
    """{player or feature: text} of a <source> or <dest>, without the empty"""
    body = re.search(rf"<{name}>(.*?)</{name}>", phrase, re.S)
    texts = {}
    for names, text in re.findall(r'(?m)^\s*([^:\n]+?)\s*:\s*"(.*)"\s*$',
                                  body[1] if body else ""):
        if text:
            texts.update({one.strip(): text for one in names.split(",")})
    return texts


def phrases(content):
    content = re.sub(r"(?m)^#.*\n", "", content)
    for phrase in re.findall(r"<phrase>(.*?)</phrase>", content, re.S):
        name = re.search(r"(?m)^\s*id:\s*(\S+)", phrase)
        if name:
            yield name[1], phrase


def english_texts(content):
    """{(id, player or feature, text)}"""
    return {(name, player, text) for name, phrase in phrases(content)
            for player, text in section(phrase, "dest").items()}


def values_in(text):
    """What a number or a name takes the place of"""
    conversions = re.findall(r"%[-+0-9.*]*(?:hh|h|ll|l|z)?[a-zA-Z]",
                             text.replace("%%", ""))
    return conversions, set(re.findall(r"\{\d\}", text))


def translated_texts(content):
    """The English texts a language has a translation of, in the same form"""
    done = set()
    for name, phrase in phrases(content):
        translations = section(phrase, "dest")
        done.update((name, player, text)
                    for player, text in section(phrase, "source").items()
                    if player in translations
                    and values_in(translations[player]) == values_in(text))
    return done


def forms_of(language):
    """The forms of a plural it needs"""
    rules = (ROOT / "tools/plugin_texts.pl").read_text(encoding="utf-8")
    rule = re.search(rf'\b"?{language}"? => "(\w+)"', rules)
    return ["_OTHER"] + ["_" + form for form in
                         (FORMS[rule[1]] if rule else "ONE").split()]


def at(base, path):
    """The file's content in a commit, empty if it wasn't there"""
    result = subprocess.run(["git", "-C", ROOT, "show", f"{base}:{path}"],
                            capture_output=True)
    return result.stdout.decode("utf-8", "replace")


def english_files():
    yield ROOT / "apps/lang/english.lang"
    for path in sorted((ROOT / "apps/plugins").rglob("english.lang")):
        if "tests" not in path.parts:
            yield path


def languages_of_plugins():
    """apps/lang's, but for those that no font of the players can show"""
    return {path.stem for path in (ROOT / "apps/lang").glob("*.lang")
            if not path.stem.startswith("english")} - WITHOUT_FONT


def translations_of(english):
    """{language: its file's content, empty if a plugin has none}"""
    folder = english.parent
    files = {path.stem: path.read_text(encoding="utf-8")
             for path in folder.glob("*.lang")}
    if folder != ROOT / "apps/lang":
        files = {language: "" for language in languages_of_plugins()} | files
    return {language: content for language, content in files.items()
            if not language.startswith("english")}


def missing_in(english, base):
    """{id: the languages without it}"""
    wanted = english_texts(english.read_text(encoding="utf-8"))
    if base:
        wanted -= english_texts(at(base, english.relative_to(ROOT)))
    missing = defaultdict(set)
    if not wanted:
        return missing
    plurals = {name[:-4] for name, _, _ in wanted if name.endswith("_ONE")}
    for language, content in translations_of(english).items():
        done = translated_texts(content)
        forms = forms_of(language)
        for name, _, _ in wanted - done:
            form = PLURAL_FORM.search(name)
            if (not form or name[:form.start()] not in plurals
                    or form[0] in forms):
                missing[name].add(language)
    return missing


def plugins_built():
    """{name: its sources} of all in SUBDIRS and SOURCES, for any player"""
    built = {}
    for name in ("SUBDIRS", "SOURCES"):
        text = (PLUGINS / name).read_text(encoding="utf-8")
        text = re.sub(r"/\*.*?\*/", "", text, flags=re.S).replace("\\\n", " ")
        for line in re.findall(r"(?m)^\s*([^#\s]+)\s*$", text):
            path = PLUGINS / line
            name = path.stem if path.is_file() else line
            built[name] = [path] if path.is_file() else path.rglob("*.[ch]*")
    return built


def takes_texts(name, sources):
    """From files of texts, its own or another plugin's?"""
    if (PLUGINS / name / "lang/english.lang").exists():
        return True
    return any(re.search(r'#include "(plugintexts/(?!ui\.h)|lib/demo_touch\.h)',
                         path.read_text(encoding="utf-8", errors="replace"))
               for path in sources if "tests" not in path.parts)


def is_defined(name):
    """By a player's config?"""
    return any(re.search(rf"(?m)^\s*#\s*define\s+{name}\b",
                         path.read_text(encoding="utf-8", errors="replace"))
               for path in (ROOT / "firmware/export").rglob("*.h"))


def missing_names():
    """{plugin: the languages without a name for it} of those that some
    language has one for: names/LANGUAGE.plugins"""
    names = {}
    for path in (PLUGINS / "names").glob("*.plugins"):
        names[path.stem] = set(re.findall(r"(?m)^(\w[\w-]*)=\S",
                                          path.read_text(encoding="utf-8")))
    missing = defaultdict(set)
    for language in languages_of_plugins():
        for name in set().union(*names.values()) - names.get(language, set()):
            missing[name].add(language)
    return missing


def faults_of_plugins():
    """Those without files of texts that nobody has named, and the names that
    are out of date"""
    excepted = set(" ".join(ENGLISH_ONLY.values()).split())
    without = {name for name, sources in plugins_built().items()
               if not takes_texts(name, sources)}
    for name, define in ENGLISH_UNTIL.items():
        if is_defined(define):
            print(f"{name}: a player has {define} now")
        else:
            excepted.add(name)
    for name in sorted(without - excepted):
        print(f"{name} has its texts in the C: no lang/english.lang")
    for name in sorted(excepted - without):
        print(f"{name} isn't in English only any more: "
              f"take it out of the list in tools/lang_missing.py")
    return len(without ^ excepted)


def apps_with_texts_in_c(base):
    """Those on lib/ui without a file of texts, and new since base"""
    apps = set()
    for path in PLUGINS.rglob("*.c"):
        inside = path.relative_to(PLUGINS)
        if inside.parts[0] == "lib" or "tests" in inside.parts:
            continue
        if "ui_run(" not in path.read_text(encoding="utf-8", errors="replace"):
            continue
        alone = len(inside.parts) == 1
        texts = ("lang/" + inside.stem) if alone else inside.parts[0] + "/lang"
        if (PLUGINS / texts / "english.lang").exists():
            continue
        if not base or "ui_run(" not in at(base, path.relative_to(ROOT)):
            apps.add(inside.stem if alone else inside.parts[0])
    return sorted(apps)


def toasts_of_plugins():
    """What the C of every plugin gives to ui_toast()"""
    texts = {re.sub("__.*", "", name) for english in english_files()
             for name, _ in phrases(english.read_text(encoding="utf-8"))}
    texts |= {name[:-4] for name in texts if name.endswith("_ONE")}
    toasts = set()
    for path in sorted(PLUGINS.iterdir()):
        sources = {source for source in ([path] if path.is_file()
                                         else path.rglob("*.[ch]"))
                   if source.suffix in (".c", ".h")
                   and "tests" not in source.parts}
        # a header of the library with code for several plugins, as demo_touch.h
        sources |= {header for source in sources for header in
                    (PLUGINS / name for name in re.findall(
                        r'#include "(lib/\w+\.h)"',
                        source.read_text("utf-8", "replace")))
                    if header.exists()}
        toasts.update(ui_toasts.Plugin(sources, texts).toasts())
    return toasts


def bytes_in_toast(text):
    text = re.sub(r"%[-+0-9.*]*l*[du]", "0" * NUMBER_BYTES, text)
    text = re.sub(r"%s|\{\d\}", "_" * NAME_BYTES, text)
    return len(text.replace("%%", "%").encode())


def faults_of_toasts():
    """Texts that a toast has no room for, and toasts whose text isn't found"""
    header = (PLUGINS / "lib/ui/ui_widgets.h").read_text(encoding="utf-8")
    most = int(re.search(r"#define UI_TOAST_SIZE\s+(\d+)", header)[1]) - 1
    toasts = toasts_of_plugins()
    shown = {toast.id for toast in toasts}
    faults = 0

    for toast in sorted(toasts, key=str):
        place = f"{toast.source.relative_to(PLUGINS)}: {toast.function}()"
        if toast.id is None and place not in TOASTS_OF_ANOTHER_TEXT:
            print(f"{place}: which text ui_toast() shows there isn't clear: "
                  f"tools/ui_toasts.py says how it is found")
            faults += 1
    for english in english_files():
        for path in sorted(english.parent.glob("*.lang")):
            for name, phrase in phrases(path.read_text(encoding="utf-8")):
                name = re.sub("__.*", "", name)
                if not {name, PLURAL_FORM.sub("", name)} & shown:
                    continue
                for text in section(phrase, "dest").values():
                    if bytes_in_toast(text) > most:
                        print(f"{path.relative_to(ROOT)}: {name} is a toast: "
                              f"{bytes_in_toast(text)} bytes with its values, "
                              f"{most} are shown")
                        faults += 1
    return faults


def report(place, missing, new):
    languages = set().union(*missing.values())
    print(f"{len(missing)} {new}text{'s' if len(missing) > 1 else ''} without "
          f"a translation in {place}, {len(languages)} "
          f"language{'s' if len(languages) > 1 else ''}:")
    groups = defaultdict(list)
    for name, without in missing.items():
        groups[tuple(sorted(without))].append(name)
    for without, names in groups.items():
        shown = " ".join(without[:6]) + (" ..." if len(without) > 6 else "")
        print(f"  {', '.join(sorted(names))}: {shown}")


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    parser.add_argument("base", nargs="?", default="master")
    parser.add_argument("--all", action="store_true")
    parser.add_argument("--check", action="store_true")
    options = parser.parse_args()
    base = None if options.all or options.check else options.base
    faults = 0

    for english in english_files():
        missing = missing_in(english, base)
        if missing:
            report(english.parent.relative_to(ROOT), missing,
                   "new " if base else "")
            faults += len(missing)
    if options.check:
        names = missing_names()
        if names:
            report("apps/plugins/names", names, "")
        faults += len(names) + faults_of_plugins() + faults_of_toasts()
        if faults:
            sys.exit(f"{faults} faults: README.md in apps/plugins/lib/ui, "
                     f"\"Languages\", says how texts are translated")
        print("Every text has its translations. In English only:")
        for reason, names in ENGLISH_ONLY.items():
            print(f"  {reason}: {' '.join(names.split())}")
        for name, define in ENGLISH_UNTIL.items():
            print(f"  until a player has {define}: {name}")
        for name, what in ENGLISH_IN_PART.items():
            print(f"  {name}, in part: {what}")
        print(f"  no font has their letters: {' '.join(WITHOUT_FONT)}")
        return
    for app in apps_with_texts_in_c(base):
        print(f"{app} has its texts in the C: no lang/english.lang")


if __name__ == "__main__":
    main()
