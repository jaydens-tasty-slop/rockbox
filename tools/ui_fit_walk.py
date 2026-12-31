#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Walks through the apps on lib/ui in a simulator with a given UI font, and
lists the texts that don't fit.

  tools/ui_fit_walk.py BUILD_DIR CARD KEYS_LIBRARY OUT_DIR FONT [APP...]

BUILD_DIR, CARD and KEYS_LIBRARY are as for tools/ui_speech_walk.py, whose
walks these are; the library numbers the pictures as SIMDRIVE_ROOT/shot-*.bmp.
FONT is the name of a file in the card's /.rockbox/fonts.
OUT_DIR gets a picture of the screen after every key (APP-WALK-0001.png) and
the apps' own output. On a touch player the keys are a game controller's.

What can happen to a text (lib/ui/ui_fit_log.c), with the width it needs and
the width it has:
  cut      it ends in dots, or isn't there at all
  lines    the last of its lines are missing (heights)
  outside  it reaches past the top or the bottom of the screen
  overlap  another text is drawn over it
  narrow   drawn narrower, whole"""
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys

import ui_speech_walk

# Apps the speech walk doesn't have: players with speech have no such app
MORE_WALKS = [
    ("covers", "covers/covers.rock", "", [
        "6000 R*2 D S 1000 D*3 L S+ D*6", "6000 S+ D S 1000 D*4",
    ]),
    ("say again", "say_again/say_again.rock", "", [
        "1500 D*4 S 1500 S 2000 S+ D*5", "1500 S+ D S 1000 D*4",
    ]),
    ("tuner", "tuner/tuner.rock", "", ["1500 D*3 R*2 S S+ D*4",
                                       "1500 S+ D S 1000 D*4"]),
    ("rocktrack", "rocktrack/rocktrack.rock", "", ["2500 D*4 S 1500 D*3"]),
    ("pictures", "imageviewer/imageviewer.rock",
     "/Pictures/aurora borealis.jpg", [
        "3000 S D*2 S+ D*6",
    ]),
    ("gallery", "ui_gallery.rock", "", ["1500 D*8 S 1000 D*4 R*3"]),
]
# On touch players each app is also tapped, below the title bar's buttons: the
# focus of the keys may begin on Back. Places on a screen of 240 x 320.
TAPS = [[(120, 90), (120, 150), (120, 210), (60, 290), (180, 290), (120, 120),
         (120, 250)],
        [(180, 290), (120, 180), (120, 240), (60, 290), (120, 100)]]
AT_ONCE = 4             # simulators
DATE = "2026-12-23 09:41:00"


def with_pictures(script):
    """One after each key; the times of the walk stay"""
    return re.sub(r"(?<= )250(?= )", "250 shot", script + " ")


def is_touch(build):
    return "touchscreen" in (build / "apps/genlang-features").read_text()


def tap_walks(walks):
    first = {name: (name, rock, argument)
             for name, rock, argument, _ in reversed(walks)}
    return [(*app, "2500 " + " ".join(f"@{x}:{y} 500" for x, y in taps))
            for app in reversed(first.values()) for taps in TAPS]


def run(build, card, driver, stem, font, walk):
    name, rock, argument, keys = walk
    copy = pathlib.Path(f"{stem}.card")
    if copy.exists():
        shutil.rmtree(copy)
    subprocess.run(["cp", "-a", "--reflink=auto", card, copy], check=True)
    settings = copy / ".rockbox"
    (settings / "config.cfg").write_text(
        f"font: /.rockbox/fonts/{font}\ntalk menu: off\n")
    (settings / "log_text_fit").touch()
    (settings / "rocks/apps").mkdir(parents=True, exist_ok=True)
    shutil.copy(build / "apps/plugins" / rock,
                settings / "rocks/apps/autostart.rock")
    environment = dict(os.environ, LD_PRELOAD=str(driver),
                       SIMDRIVE=with_pictures(ui_speech_walk.expand(keys)),
                       SIMDRIVE_TIME=DATE, SIMDRIVE_ROOT=str(copy),
                       SDL_VIDEODRIVER="offscreen",
                       SDL_AUDIODRIVER="dummy",
                       ROCKBOX_LINK_DIR=str(copy / "link"))
    if is_touch(build):
        environment["SIMDRIVE_PAD"] = "1"
    if argument:
        environment["AUTOROCK_ARG"] = argument
    log = pathlib.Path(f"{stem}.log")
    with log.open("wb") as output:
        try:
            subprocess.run(["./rockboxui", "--nobackground", "--root", copy],
                           cwd=build, env=environment, timeout=180,
                           stdout=output, stderr=subprocess.STDOUT)
        except subprocess.TimeoutExpired:
            output.write(b"\napp: hung\n")
    for picture in copy.glob("shot-*.bmp"):
        subprocess.run(["magick", picture, f"{stem}-{picture.stem[5:]}.png"],
                       check=True)
    shutil.rmtree(copy)
    return log.read_text(errors="replace")


def findings(log):
    """(screen, what, its text, the number of the picture that shows it)"""
    screen, pictures = "", 0
    for line in log.splitlines():
        if line.startswith("simdrive: shot"):
            pictures += 1
        elif line.startswith("app: screen "):
            screen = line[12:]
        elif line.startswith("app: hung"):
            yield screen, "hung", "", pictures
        elif match := re.match(r"app: fit (\w+) (\S+) (.*)", line):
            yield screen, match[1], f"{match[2]} {match[3]}", pictures + 1


def main():
    build, card, driver, out = (pathlib.Path(p).resolve()
                                for p in sys.argv[1:5])
    font, wanted = sys.argv[5], sys.argv[6:]
    out.mkdir(parents=True, exist_ok=True)
    walks = [(name, rock, argument, keys)
             for name, rock, argument, scripts
             in ui_speech_walk.WALKS + MORE_WALKS
             for keys in scripts if not wanted or name in wanted]
    if is_touch(build):
        walks += tap_walks(walks)
    chosen = [walk for walk in walks
              if (build / "apps/plugins" / walk[1]).exists()]
    for name in dict.fromkeys(walk[0] for walk in walks
                              if walk not in chosen):
        print(f"{name}: not built, left out")

    count, seen, numbers = 0, set(), {}
    with concurrent.futures.ThreadPoolExecutor(AT_ONCE) as pool:
        runs = []
        for walk in chosen:
            number = numbers[walk[0]] = numbers.get(walk[0], 0) + 1
            stem = out / f"{walk[0].replace(' ', '_')}-{number}"
            runs.append((walk[0], stem, pool.submit(
                run, build, card, driver, stem, font, walk)))
        for name, stem, log in runs:
            for screen, what, text, picture in findings(log.result()):
                if (name, screen, what, text) in seen:
                    continue
                seen.add((name, screen, what, text))
                count += what != "narrow"
                print(f"{name}\t{screen}\t{what}\t{text}\t"
                      f"{stem.name}-{picture:04}")
            sys.stdout.flush()
    print(f"{count} findings")
    return min(count, 100)


if __name__ == "__main__":
    sys.exit(main())
