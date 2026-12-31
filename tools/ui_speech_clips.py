#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The plugin UI library's table from English texts to Rockbox's voice clips.

  tools/ui_speech_clips.py            writes apps/plugins/lib/ui/ui_speech_clips.h
  tools/ui_speech_clips.py --check    fails if that file is out of date
  tools/ui_speech_clips.py --missing  the words and texts of the apps that have
                                      no clip, the most used first

Run it after a change to english.lang or to the apps' texts. The table has
the clips whose words appear in a string of an app that uses lib/ui; words it
doesn't have are spelled. Only phrases every player has are used, and those
that players with HAVE_SPOKEN_WORDS have for just this (VOICE_APPS_...).
"""
import collections
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PLUGINS = ROOT / "apps/plugins"
TABLE = PLUGINS / "lib/ui/ui_speech_clips.h"
OURS = "VOICE_APPS_"    # ids that only some players have
MOST_WORDS = 6          # MOST_WORDS in ui_speech_words.c

# Texts of a language file that nobody hears
SILENT_ID = re.compile(r"_(HELP|ABOUT|CREDITS)$")
# ui_weekday() has another text for speech
SPOKEN_OTHERWISE = {"LANG_WEEKDAY_SUNDAY"}
# Not to be shown, only looked into
RB_STR = re.compile(r"rb->str\([^)]*\)")
CORE_ID = re.compile(r"\bLANG_[A-Z0-9_]+\b")

# What the apps write in another way than english.lang
ALIASES = {
    "am": "a m", "pm": "p m", "hz": "hertz", "khz": "kilohertz",
    "db": "decibel", "ms": "milliseconds", "min": "minutes",
    "mins": "minutes", "sec": "seconds", "secs": "seconds", "hr": "hours",
    "kbps": "kilobits per second", "folders": "folder",
    "kb": "kibibyte",
    "you win": "you won", "wins": "won", "high scores": "records", "photo": "picture",
    "read": "red",          # "can't be read"
    "preferences": "settings",
    "mon": "monday", "tue": "tuesday", "wed": "wednesday", "thu": "thursday",
    "fri": "friday", "sat": "saturday", "sun": "sunday",
}
# Said by the library itself, or made of parts an app puts together
ALWAYS = ["on", "off", "of", "yes", "no", "percent"] + list(ALIASES)

FORMAT = re.compile(r"%[-+ #0-9.*]*(?:hh|h|ll|l|z)?[a-zA-Z%]")
STRING = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
WORD_RUN = re.compile(r"[A-Za-z][A-Za-z0-9']*(?:[ -][A-Za-z][A-Za-z0-9']*)*")
# Calls whose strings nobody reads
NOT_SHOWN = re.compile(
    r"\b(ui_log|strcmp|DEBUGF|LOGF|logf|debugf|dev_msg|open|creat|file_exists)"
    r"\s*\([^;]*;")
# Pages of text, not spoken
LONG_TEXT = re.compile(r'\.(name|help|about)\s*=\s*("([^"\\]|\\.)*"\s*)+')


def fnv(text):
    value = 2166136261
    for byte in text.encode():
        value = (value ^ byte) * 16777619 & 0xFFFFFFFF
    return value >> 12


def spoken_word(phrase):
    """What a phrase for players with HAVE_SPOKEN_WORDS only says, or \"\""""
    found = re.search(r'<voice>.*?^\s*spoken_words: "(.*?)"', phrase,
                      re.S | re.M)
    return found.group(1) if found else ""


def phrases(path):
    """(id, the rest) of a language file"""
    language = path.read_text(encoding="utf-8")
    for phrase in re.findall(r"<phrase>(.*?)</phrase>", language, re.S):
        yield re.search(r"id: (\S+)", phrase).group(1), phrase


def read_clips():
    """Text (lower case, words apart by a space) -> id"""
    spoken, shown, words = {}, {}, {}
    for name, phrase in phrases(ROOT / "apps/lang/english.lang"):
        if spoken_word(phrase):
            words[spoken_word(phrase).lower()] = name
            continue
        if re.search(r"(?m)^\s*[^\s*].*: none$", phrase):
            continue            # some players don't have it
        for tag, texts in (("voice", spoken), ("source", shown)):
            part = re.search(rf"<{tag}>(.*?)</{tag}>", phrase, re.S).group(1)
            every_player = re.search(r'^\s*\*: "(.*)"', part, re.M)
            text = every_player.group(1).strip() if every_player else ""
            if tag == "voice" and not text:
                break           # no clip
            if WORD_RUN.fullmatch(text) and len(text) > 1:
                texts.setdefault(text.lower().replace("-", " "), name)
    return {**words, **shown, **spoken}


def app_files():
    users = [f for f in PLUGINS.rglob("*.c") if "lib/ui/ui.h" in
             f.read_text(encoding="utf-8", errors="replace") or
             f.parent == PLUGINS / "lib/ui"]
    users += [f for f in PLUGINS.rglob("*.h") if "lib/ui/ui.h" in
              f.read_text(encoding="utf-8", errors="replace")]
    folders = {f.parent for f in users if f.parent != PLUGINS}
    files = {f for d in folders for f in d.glob("*.[ch]")} - {TABLE}
    return sorted(files | {f for f in users if f.parent == PLUGINS})


def language_files():
    return sorted([*PLUGINS.rglob("lang/english.lang"),
                   *PLUGINS.glob("lang/*/english.lang")])


def translated_texts():
    """The texts that apps have in a language file"""
    for path in language_files():
        for name, phrase in phrases(path):
            if not SILENT_ID.search(name):
                source = re.search(r"<source>(.*?)</source>", phrase, re.S)
                yield from set(re.findall(r'^\s*\S+: "~?(.*)"',
                                          source.group(1), re.M))


def ids_without_clip():
    """Rockbox's own ids that such an app shows, and that have no voice"""
    voices = {name: re.search(r'<voice>.*?"(.+?)"', phrase, re.S)
              for name, phrase in phrases(ROOT / "apps/lang/english.lang")}
    for path in language_files():
        for source in sorted(path.parent.parent.glob("*.[ch]")):
            for name in CORE_ID.findall(RB_STR.sub("", source.read_text())):
                if (name in voices and not voices[name]
                        and name not in SPOKEN_OTHERWISE):
                    yield f"{source.name}: {name}"


def app_texts():
    """The strings of the apps, without comments and formats"""
    counts = collections.Counter()
    for text in translated_texts():
        counts[FORMAT.sub("  ", text).strip()] += 1
    for path in app_files():
        source = path.read_text(encoding="utf-8", errors="replace")
        source = re.sub(r"/\*.*?\*/", "", source, flags=re.S)
        source = re.sub(r"(?m)^\s*#\s*(include|error|if|pragma).*", "", source)
        source = NOT_SHOWN.sub("", LONG_TEXT.sub("", source))
        source = re.sub(r'"\s*\n\s*"', "", source)
        for text in STRING.findall(source):
            text = re.sub(r"\\x[0-9a-fA-F]{2}|\\.", " ", text)
            text = FORMAT.sub("  ", text)
            if re.search(r"[A-Za-z]{2}", text) and "/" not in text[:1]:
                counts[text.strip()] += 1
    return counts


def split(text, clips):
    """What is said for a text: (words, id) or (word, None), as
    ui_speech_words.c does"""
    for run in WORD_RUN.findall(text):
        words = run.lower().replace("-", " ").split(" ")
        while words:
            for count in range(min(len(words), MOST_WORDS), 0, -1):
                part = " ".join(words[:count])
                if part in clips:
                    break
            yield part, clips.get(part)
            words = words[count:]


def write_table(clips, texts):
    used = {name: clips[name] for name in ALWAYS if name in clips}
    for text in texts:
        used.update((part, clip) for part, clip in split(text, clips) if clip)
    hashes = {}
    for text, clip in used.items():
        other = hashes.setdefault(fnv(text), (text, clip))
        if other[0] != text:
            sys.exit(f"'{text}' and '{other[0]}' have the same hash")
    rows = "".join(f"    {'WORD' if clip.startswith(OURS) else 'CLIP'}"
                   f"(0x{key:05x}, {clip}){'' if clip.startswith(OURS) else ','}"
                   f" /* {text} */\n"
                   for key, (text, clip) in sorted(hashes.items()))
    return ("/* SPDX-License-Identifier: GPL-2.0-or-later */\n"
            "/* Made by tools/ui_speech_clips.py: run it after a change to\n"
            " * english.lang or to the texts of the apps. The clips the apps' "
            "texts use, by\n * the hash of their words. WORD: only with"
            " HAVE_SPOKEN_WORDS. */\n" + rows)


def show_missing(clips, texts):
    words, whole = collections.Counter(), collections.Counter()
    for text, count in texts.items():
        parts = list(split(text, clips))
        unknown = [part for part, clip in parts if not clip and len(part) > 1]
        for word in unknown:
            words[word] += count
        if unknown and len(parts) <= 4:
            whole[text] += count
    print("Words:", ", ".join(f"{w} {n}" for w, n in words.most_common(150)))
    print("\nTexts of up to four words:")
    for text, count in whole.most_common():
        print(f"{count:4} {text}")


def main():
    clips = read_clips()
    clips.update((alias, clips[text]) for alias, text in ALIASES.items())
    texts = app_texts()
    if "--missing" in sys.argv:
        show_missing(clips, texts)
        return
    table = write_table(clips, texts)
    if "--check" in sys.argv:
        if not TABLE.exists() or TABLE.read_text() != table:
            sys.exit(f"{TABLE.name} is out of date: run {sys.argv[0]}")
        silent = sorted(set(ids_without_clip()))
        if silent:
            sys.exit("no voice clip for " + ", ".join(silent))
        return
    TABLE.write_text(table)
    every, ours = table.count("CLIP("), table.count("WORD(")
    print(f"{every} clips, {4 * every} bytes; {ours} words more, {4 * ours}"
          " bytes, with HAVE_SPOKEN_WORDS")


if __name__ == "__main__":
    main()
