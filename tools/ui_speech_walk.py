#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Walks through the apps on lib/ui in a simulator with keys, with the voice
menus on, and lists what each says for each place the focus stops at.

  tools/ui_speech_walk.py BUILD_DIR CARD KEYS_LIBRARY OUT_DIR [APP...]

BUILD_DIR is a simulator's, configured with AUTOROCK so that it opens
/.rockbox/rocks/apps/autostart.rock with the file named in AUTOROCK_ARG.
CARD is a folder with .rockbox and what the apps open; every walk gets a copy.
KEYS_LIBRARY is preloaded, and plays the keys that SIMDRIVE names. The apps'
own output is kept in OUT_DIR.

A place that says nothing is a finding, and so is one that says what the last
one said: who only hears it can't tell whether the focus moved. A word without
a clip is said letter by letter; one that ui_speech_spelled.txt doesn't have is
a finding too, until it gets a clip, or --accept-spelled (after OUT_DIR) adds it
to that file. The exit status is the number of findings."""
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys
import textwrap

import ui_speech_log

# App, plugin, the file it opens, and walks: each starts the app anew. U, D,
# L, R and S are the keys, S+ is held; "D*4" is four of them.
WALKS = [
    ("calc", "calc/calculator.rock", "", [
        "U*6 L D*6 R D*2 R U*5 R D*6 S",
        "S R S L D S U*6 S D*4",                        # history
        "U*7 L*3 R S D*2 R*5 D L*5 D R*5 D L*5",        # Sci
        "U*7 L*3 R*2 S D*9",                            # the tools
    ]),
    ("clock", "clockapp/clock.rock", "", [
        "D*5 U*5 S 800 S D S",
        "D S D*2 S R*13 U L",                           # alarms
        "D*2 S S 1500 R S R",                           # stopwatch
        "D*3 S R*4 U*2 D S 1500 R S R",                 # timer
        "D*4 S D*6 S S R S",                            # game clock
        "S+ D*5",
    ]),
    ("solitaire", "cards/solitaire.rock", "", [
        "1500 D R*7 U L*3 S*2 D*3 R S U S*6 D S R S L U*2 S S S+ D*8",
        "1500 U R S S S L S*3 S+ D*2 S D*5 L S+ D*4 S D*3",
    ]),
    ("blackjack", "cards/blackjack.rock", "", [
        "1000 L R*2 L S 3000 R L S 2500 S 2500 S 3000 S 3000 R S 3000 U D",
        "S+ D*6 S+ D*2 S D*5",
    ]),
    ("dice", "tabletop/dice.rock", "", [
        "S 2000 U*2 S D*2 L*2 S D*4 L 800 R*2 S",
        "L S 1000 S U R*2 S U R*3 S D*5 R*3 S",         # another set
        "S+ S 1000 S 2000 S 2000 S+ D",                 # a coin
        "S+ D S 1000 S 1500 U D L U*2 S+",              # a number
        "S 1500 S 1500 S+ D*2 S D*3",                   # history
    ]),
    ("scores", "tabletop/dart_scorer.rock", "", [
        "D U S D*6 S 1000 S R S D S*2 U*4 D*5 L*2 R*4 S S S+ D*4",
        "D S D*5 S 1000 R*2 D R S D*2 R S U*3 R*2 D*4 S S+ D*4 S D*3",
    ]),
    ("calendar", "calendarapp/calendar.rock", "", [
        "R*3 D*2 S 800 D*3 S+ D*3",
        "S+ D S 800 D*3 S 800 D*8",
        "S+ D*2 S 800 D*8 S",
        "S+ D*3 S 800 D*6",
    ]),
    ("notes", "notes/notes.rock", "", [
        "D*6 U*2 S 800 D*6 S+ D*6",
        "D S 800 D*3 S R L D S",
        "S+ D*5 S 1000 D*3",
    ]),
    ("properties", "filetools/properties.rock",
     "/Books/Northern Winds.txt", ["1500 D*8 S+ D*5", "1500 D*3 S 1500 D*3"]),
    ("properties", "filetools/properties.rock", "/Music",
     ["2500 D*8 S+ D*5"]),
    ("search", "filetools/search.rock", "", [
        "D*5 U*5 S 1000 D*3", "D S 800 D*4 S 800 D*4 S 3000 D*4",
    ]),
    ("playing time", "filetools/playing_time.rock", "",
     ["2000 D*6 R*2 S S+ D*4"]),
    ("reader", "reader/reader.rock", "/Books/Northern Winds.txt", [
        "3000 R*2 L D*4 S 2500 R*2 D S 800 D*3 S+ D*9",
        "3000 S 2500 S+ D S 1000 D*3 L S+ D*2 S 1000 R*2 S",
    ]),
    ("lyrics", "lyrics/lrcplayer.rock", "", [
        "1500 D*4 S 1000 S+ D*8", "1500 S+ S 1000 D*5 R*2",
    ]),
    ("player info", "playerinfo/playerinfo.rock", "", [
        "2000 D*6 U S 1500 D*4", "1000 D S 1500 D*4", "1000 D*2 S 2000 D*4 S",
        "1000 D*3 S 2500 D*4 R S 1000", "S+ D*4",
    ]),
    ("wave", "waveview/wavview.rock", "/Songs/a16.wav", [
        "2000 D*2 S 1500 R*3 L U D S 800 S S+ D*5",
    ]),
    ("lamp", "ambient/lamp.rock", "", [
        "S 500 R L U*2 D S+ D*5", "S+ S 800 D*4 S", "S+ D S 800 D*4",
    ]),
    ("metronome", "beat/metronome.rock", "", [
        "D*6 U*6 R*2 L S 1000 S S+ D*6", "S+ S 800 D*6", "S+ D S 800 D*6",
        "S+ D*2 S 800 D*6",
    ]),
    ("pitch", "pitch/pitch_screen.rock", "", [
        "R*2 L D*6 S R S+ D*6", "S+ S 800 D*5", "S+ D S 800 D*5",
        "S+ D*2 S 800 D*5",
    ]),
    ("visualizer", "visualizer/visualizer.rock", "",
     ["1500 R*3 L S S+ D*6", "S+ D S 800 D*5"]),
    ("gotchi", "gotchi/gotchi.rock", "", ["1500 S D*3 S+ D*5"]),
    ("chat", "bluetooth/rocktochat.rock", "", [
        "1500 D*4 S 1500 D*4", "1500 S+ D*4"]),
    ("chess", "bluetooth/chessbox.rock", "",
     ["1500 D*4 S 1500 S 800 S U*2 S 800 L S+ D*6",
      # against the computer, which answers
      "2500 D 500 S 1500 S 15000 S 2000 U 2000 U 2000 S"
      " 20000 U 1500 S"]),
    ("checkers", "bluetooth/btcheckers.rock", "",
     ["1500 D*4 S 1500 R D*3 S U S L"]),
    ("go", "bluetooth/btgo.rock", "", ["1500 D*4 S 1500 R D*3 S U S L"]),
    ("broadside", "bluetooth/broadside.rock", "",
     ["1500 S 1500 S 1500 S 3000 R S 5000 L"]),
    ("blockduel", "bluetooth/blockduel.rock", "", ["1500 D*4 S 1500"]),
    ("ribbons", "bluetooth/ribbons.rock", "", ["1500 D*4 S 1500"]),
    ("pong", "bluetooth/btpong.rock", "", ["1500 D*4 S 1500"]),
    ("jet island", "jetisland.rock", "", ["2500 D*4 S 1500 S+ D*4"]),
    ("micro city", "microcity.rock", "", ["2500 D*4 S 2500 R*2 S 800 R*3 D*2"
                                          " S+ D*6"]),
    ("rock88", "rock88.rock", "", ["2500 D*4 S 1500 S+ D*4"]),
    ("rockblox1d", "rockblox1d.rock", "", ["2500 D*3 S 1500 S+ D*4"]),
    ("rockcraft", "rockcraft.rock", "", ["2500 D*4 S 2500 S+ D*8"]),
    ("dewpoint", "tilt/dewpoint/dewpoint.rock", "", ["2000 D*4 S S+ D*4"]),
    ("marble", "tilt/marbletray/marbletray.rock", "",
     ["2000 D*4 S 1500 S+ D*5"]),
    ("kite", "tilt/canyonkite/canyonkite.rock", "",
     ["2000 D*4 S 1500 S+ D*5"]),
    ("midi", "tunes/midi.rock", "/Songs/song.mid", [
        "2500 L R*3 S*2 U R*2 U R S S S+ D*4",
        "2500 S+ S 1000 D*2 S 1500", "2500 S+ D S 1000 D*3 S R",
        "2500 S+ D*2 S 1000 R*2 D*3", "2500 S+ D*3 S 1000 D*5 S",
    ]),
    ("modules", "tunes/mikmod.rock", "/Songs/song.mod", [
        "2500 L R*3 S*2 U R*2 U R S S S+ D*4",
        "2500 S+ D S 1000 D*3 S R", "2500 S+ D*3 S 1000 D*5 S",
    ]),
    ("sudoku", "sudoku/sudoku.rock", "", [
        "1000 R*2 U S R*3 S D S D*6 R*3 D R*2 S L S U*2 S S R S S",
        "S+ D*9", "S+ D*8 S D*3 S", "S+ D*4 S",
    ]),
    ("camera", "camera/start/camera.rock", "", [
        "2000 S 2000 D S 3000 S 1500 R 1500 R L S+ D", "2000 S+ 800 D*7 S",
    ]),
    ("authenticator", "authenticator/otp.rock", "", [
        "1500 D*4 U*2 S 1000 D*2 S 800 D*5", "S+ D*6", "D*5 S 800 D*2",
    ]),
    ("keybox", "keybox/keybox.rock", "", [
        "1500 S 800 D*2 L*7 U*4 R S D*5 S 1000 S+ D*5",
        "1500 S 800 U*3 S D*4 L S U*4 R*7",             # signs
    ]),
    ("chess games", "chess_games/chess_games.rock", "/Songs/games.pgn", [
        "1500 D*2 S 1500 R*4 S+ D*5",
    ]),
    ("elements", "periodic_table/periodic_table.rock", "", ["1500 R*2 D*2 S 1000 S+ D*4"]),
    ("solo", "puzzles/sgt-solo.rock", "", [
        "2000 D*8", "2000 D*3 S 1500 D*3 S 2500 L",
    ]),
    ("sand", "tilt/sandpicture/sandpicture.rock", "", ["2000 D*3 S S+ D*5"]),
    ("level", "tilt/spiritlevel/spiritlevel.rock", "", ["2000 D*3 S S+ D*4"]),
]

START_MS = 3500
SPELLED = pathlib.Path(__file__).with_name("ui_speech_spelled.txt")
ACCEPT = "--accept-spelled"
AT_ONCE = 3             # simulators


def expand(keys):
    """"D*2 S" as the key library has it, with time to look between them"""
    script = [str(START_MS)]
    for word in keys.split():
        key, _, count = word.partition("*")
        key = key.replace("S+", "S++")      # longer than the second it takes
        script += [key] if key.isdigit() else [key, "250"] * int(count or 1)
    return " ".join(script + ["500", "q"])


def run(build, card, driver, log, rock, argument, keys):
    copy = log.with_suffix(".card")
    if copy.exists():
        shutil.rmtree(copy)
    # no data is copied where the file system shares it
    subprocess.run(["cp", "-a", "--reflink=auto", card, copy], check=True)
    settings = copy / ".rockbox"
    (settings / "config.cfg").write_text("talk menu: on\n")
    (settings / "rocks/apps").mkdir(parents=True, exist_ok=True)
    built = build / "apps/plugins" / rock
    shutil.copy(built, settings / "rocks/apps/autostart.rock")
    # The camera's .rock only starts its overlay, built one folder above it
    for overlay in built.parent.parent.glob("*.ovl"):
        shutil.copy(overlay, settings / "rocks/apps")
    script = expand(keys)
    environment = dict(os.environ, SIMDRIVE=script, LD_PRELOAD=str(driver),
                       SDL_VIDEODRIVER="offscreen",
                       SDL_AUDIODRIVER="dummy")
    if argument:
        environment["AUTOROCK_ARG"] = argument
    # no other simulator is near: its messages would move the lists
    environment["ROCKBOX_LINK_DIR"] = str(copy / "link")
    with log.open("wb") as output:
        try:
            subprocess.run([str(build / "rockboxui"), "--nobackground",
                            "--root", str(copy)], cwd=build, env=environment,
                           timeout=180, stdout=output,
                           stderr=subprocess.STDOUT)
        except subprocess.TimeoutExpired:
            output.write(b"\napp: hangs\n")
    shutil.rmtree(copy)
    return log.read_text(encoding="utf-8", errors="replace")


def events(log, words):
    """(screen, what happened, its target, what was said then)"""
    screen, happened, target, said = "", "", "", []
    for line in log.splitlines():
        if not line.startswith("app: "):
            continue
        kind, _, rest = line.removeprefix("app: ").partition(" ")
        if kind == "clips":
            said.append(ui_speech_log.sentence(rest.split(), words))
        elif kind in ("look", "activate", "screen", "leave"):
            if happened:
                yield screen, happened, target, "; ".join(said)
            happened, target, said = kind, rest, []
            if kind == "screen":
                screen = rest
    yield screen, happened, target, "; ".join(said)


def allowed_spellings():
    """The words that may be spelled: what is on the test card, and words of
    the apps that have no clip"""
    lines = SPELLED.read_text(encoding="utf-8").splitlines()
    return {word for line in lines if not line.startswith("#")
            for word in line.split()}


def spelled_in(text):
    """The words said letter by letter; single letters are meant so"""
    return {word for word in re.findall(r"\[([^\]]+)\]", text)
            if len(word) > 1}


def report_spelled(spelled, accept):
    new = {word: sorted(names) for word, names in spelled.items()
           if word not in allowed_spellings()}
    for word, names in sorted(new.items()):
        print(f"spelled: {word} ({', '.join(names)})  <-- NEW")
    if new and accept:
        with SPELLED.open("a", encoding="utf-8") as file:
            file.write(textwrap.fill(" ".join(sorted(new)), 78) + "\n")
        return 0
    return len(new)


def report(name, log, words, spelled):
    findings, last_target, last_text, answered = 0, None, None, False
    if "app: hangs" in log:
        print("  <-- HANGS")
        findings = 1

    steps = list(events(log, words)) + [("", "", "", "")]
    for (screen, happened, target, text), after in zip(steps, steps[1:]):
        finding = ""
        # a row that still slides in is said when it has arrived
        answered |= after[1] == "look" and after[2] == target and bool(after[3])
        if happened == "screen":
            print(f"  {name}: {screen}")
            last_target = last_text = None
        elif happened == "look" and target != last_target:
            finding = "" if text or answered else "  <-- SILENT"
            if text and text == last_text:
                finding = "  <-- THE SAME"
        findings += bool(finding)
        for word in spelled_in(text):
            spelled.setdefault(word, set()).add(name)
        if text or finding:
            mark = "press" if happened == "activate" else ""
            print(f"    {mark:5} {target:>4}  {text}{finding}")
        answered = happened == "activate" and bool(text)
        if happened == "look":
            last_target, last_text = target, text
    return findings


def is_built(build, rock):
    return (build / "apps/plugins" / rock).exists()


def main():
    build, card, driver, out = (pathlib.Path(p).resolve()
                                for p in sys.argv[1:5])
    wanted = [name for name in sys.argv[5:] if name != ACCEPT]
    spelled = {}
    words = ui_speech_log.clip_words(build)
    findings = 0

    out.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(AT_ONCE) as pool:
        chosen = [(name, rock, argument, keys)
                  for name, rock, argument, walks in WALKS for keys in walks
                  if not wanted or name in wanted]
        # a player has other plugins for some of them
        for name, rock in dict.fromkeys((name, rock)
                                        for name, rock, *_ in chosen
                                        if not is_built(build, rock)):
            print(f"{name}: {rock} isn't built, left out")
        chosen = [app for app in chosen if is_built(build, app[1])]
        runs = [(name, keys, pool.submit(run, build, card, driver,
                                         out / f"{name}-{number}.log", rock,
                                         argument, keys))
                for number, (name, rock, argument, keys) in enumerate(chosen)]
        for name, keys, log in runs:
            print(f"{name}, {keys}")
            findings += report(name, log.result(), words, spelled)
            sys.stdout.flush()
    findings += report_spelled(spelled, ACCEPT in sys.argv)
    print(f"{findings} findings")
    return min(findings, 100)


if __name__ == "__main__":
    sys.exit(main())
