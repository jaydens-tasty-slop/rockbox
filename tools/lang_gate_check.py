#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Do entries of english.lang that are for some players only stay theirs?

  tools/lang_gate_check.py [--feature spoken_words] [--jobs N] [LANGUAGE...]

Makes every language's .lng and voice strings, and the core's texts and ids,
as the build does (updatelang, genlang), from english.lang and from an english.lang without what only the
feature's players have, for players without the feature: each pair has to be
the same, byte for byte. For players with it, voice-only entries (VOICE_...)
may add ids and voice strings, and the .lng has to be the same.

What belongs to the feature: a phrase with a line "feature: ..." and only
"none" otherwise, or whose id starts as those phrases' do (VOICE_APPS_), and
the feature's lines in other phrases. So a "*:" that should be "none" shows.
"""
import argparse
import concurrent.futures
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
LANGUAGES = ROOT / "apps/lang"
PREFIXES = {"spoken_words": "VOICE_APPS_"}


def features():
    """Every name in features.txt"""
    text = (ROOT / "apps/features.txt").read_text()
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r"(?m)^\s*#(?:.*\\\n)*.*", "", text)
    return text.split()


def without(english, feature):
    """english.lang as it would be without the feature's entries"""
    def phrase(match):
        text = match.group(0)
        name = re.search(r"id: (\S+)", text).group(1)
        prefix = PREFIXES.get(feature)
        if prefix and name.startswith(prefix):
            return ""
        lines = re.sub(rf"(?m)^\s+{feature}: .*\n", "", text)
        others = re.findall(r"(?m)^    \S+: (.*)$", lines)
        if lines != text and all(value == "none" for value in others):
            return ""
        return lines
    return re.sub(r"<phrase>.*?</phrase>\n", phrase, english, flags=re.S)


def tool(name, *arguments):
    result = subprocess.run([ROOT / "tools" / name, *arguments],
                            capture_output=True, text=True)
    if result.returncode or not result.stderr.isspace() and result.stderr:
        raise RuntimeError(f"{name}: {result.stderr.strip()[:300]}")


def core_files(work, english, players):
    """{player: its lang.h, lang_core.c and lang_enum.h}"""
    results = {}
    for player, names in players.items():
        folder = work / player / "lang"
        folder.mkdir(parents=True)
        tool("genlang", f"-e={english}", f"-p={folder}",
             f"-t={player}:{':'.join(names)}", english)
        results[player] = "".join(
            path.read_text(encoding="utf-8").replace(str(english), "")
            .replace(str(work), "")
            for path in (folder / "lang.h", folder / "lang_core.c",
                         work / player / "lang_enum.h"))
    return results


def check_core(english, bare, players, feature, folder):
    now = core_files(folder / "core-now", english, players)
    before = core_files(folder / "core-before", bare, players)
    return [f"{player}: the core's texts or ids change"
            for player in players
            if feature not in players[player]
            and now[player] != before[player]]


def compiled(work, english, language, players):
    """{player: (.lng, voice strings)}"""
    work.mkdir()
    source = work / "all.lang"
    tool("updatelang", english, LANGUAGES / f"{language}.lang"
         if language != "english" else english, source)
    results = {}
    for player, names in players.items():
        # a folder each: genlang keeps the ids of the first beside its .lng
        (work / player).mkdir()
        lng, voice = work / player / "out.lng", work / player / "out.vstrings"
        tool("genlang", f"-e={english}", f"-t={player}:{':'.join(names)}",
             "-i=1", f"-b={lng}", f"-c={voice}", source)
        results[player] = lng.read_bytes(), voice.read_bytes()
    return results


def check(language, english, bare, players, feature, folder):
    now = compiled(folder / f"{language}-now", english, language, players)
    before = compiled(folder / f"{language}-before", bare, language, players)
    faults = []
    for player in players:
        for kind, new, old in zip((".lng", "voice strings"), now[player],
                                  before[player]):
            if new == old:
                continue
            if feature in players[player] and kind != ".lng":
                continue
            faults.append(f"{language}, {player}: its {kind} changes"
                          f" ({len(old)} to {len(new)} bytes)")
    with_it = [p for p in players if feature in players[p]]
    if all(now[p][1] == before[p][1] for p in with_it):
        faults.append(f"{language}: {feature} adds nothing to the voice strings")
    return faults


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--feature", default="spoken_words")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("languages", nargs="*")
    options = parser.parse_args()
    feature = options.feature
    everything = features()
    if feature not in everything:
        sys.exit(f"{feature} isn't in apps/features.txt")
    others = [name for name in everything if name != feature]
    small = [name for name in others if name in (
        "rtc", "lcd_bitmap", "recording", "tagcache", "lowmem", "radio")]
    players = {"bare": ["none_at_all"], "small": small, "full": others,
               "speaks": small + [feature], "full_speaks": everything}
    text = (LANGUAGES / "english.lang").read_text(encoding="utf-8")
    languages = options.languages or sorted(
        path.stem for path in LANGUAGES.glob("*.lang"))

    with tempfile.TemporaryDirectory() as name:
        folder = pathlib.Path(name)
        english, bare = folder / "now/english.lang", folder / "bare/english.lang"
        for path, content in ((english, text), (bare, without(text, feature))):
            path.parent.mkdir()
            path.write_text(content, encoding="utf-8")
        with concurrent.futures.ThreadPoolExecutor(options.jobs) as pool:
            lists = pool.map(lambda language: check(
                language, english, bare, players, feature, folder), languages)
            faults = [fault for found in lists for fault in found]
        faults += check_core(english, bare, players, feature, folder)
    print("\n".join(faults) or f"{len(languages)} languages: only players with"
          f" {feature} have its entries, and only in the voice file")
    return bool(faults)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except RuntimeError as error:
        sys.exit(str(error))
