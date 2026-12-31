#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What an app that uses lib/ui said, in words, from a simulator's output.

  tools/ui_speech_log.py BUILD_DIR SIM_LOG

BUILD_DIR is the simulator's: its lang_enum.h numbers the clips. Letters that
were spelled show as [undo]. The other lines of the apps' log stay, so it
shows which key or screen each was said for."""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
UNITS = ["", "", "", "milliseconds", "seconds", "minutes", "hours",
         "kilohertz", "decibel", "percent", "", "", "", "hertz", "megabytes"]         # UNIT_* in apps/talk.h


def clip_words(build):
    numbers, value = {}, -1
    for line in (build / "lang_enum.h").read_text().splitlines():
        match = re.match(r"\s*(\w+)\s*(?:=\s*(\w+))?\s*,", line)
        if match:
            value = int(match.group(2), 0) if match.group(2) else value + 1
            numbers[match.group(1)] = value
    words = {}
    language = (ROOT / "apps/lang/english.lang").read_text(encoding="utf-8")
    for phrase in re.findall(r"<phrase>(.*?)</phrase>", language, re.S):
        name = re.search(r"id: (\S+)", phrase).group(1)
        voice = re.search(r"<voice>(.*?)</voice>", phrase, re.S).group(1)
        texts = re.findall(r': "(.*)"', voice)
        if name in numbers and texts:
            text = texts[0]
            letter = name.startswith("VOICE_CHAR_") and len(text) == 1
            words[numbers[name]] = f"[{text.lower()}]" if letter else text
    return words


def in_words(clip, words):
    if clip >> 24:
        unit, decimals = clip >> 27, clip >> 24 & 7
        value = clip & 0xFFFFFF
        number = str(value)
        if decimals:
            number = f"{value / 10 ** decimals:g}"
        name = UNITS[unit] if unit < len(UNITS) else ""
        if value == 1 and name in ("seconds", "minutes", "hours"):
            name = name[:-1]
        return f"{number} {name}".strip()
    text = words.get(clip, f"<{clip}?>")
    return "," if not text.strip() else text


def sentence(clips, words):
    said = " ".join(in_words(int(clip), words) for clip in clips)
    said = said.replace("] [", "")
    said = re.sub(r"\](?= ,)", "]", said).replace(" ,", ",")
    said = re.sub(r"\],(?= \[)", "]", said)
    return said.strip(" ,")


def main():
    build, log = map(pathlib.Path, sys.argv[1:3])
    words = clip_words(build)
    for line in log.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("app: clips"):
            print("    says:", sentence(line.split()[2:], words) or "(nothing)")
        elif line.startswith("app: "):
            print(line)


if __name__ == "__main__":
    main()
