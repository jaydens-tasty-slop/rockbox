#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""ported_games.py NAME GAME SECONDS [DATA]: plays a game built by
ported_games.make with random keys for so many seconds, again and again on one
save file, and says what its address checks found. Exit status 1: it wrote
outside a variable, or crashed. All faults are in faults.txt beside GAME."""

import re
import shutil
import subprocess
import sys
import time
from collections import Counter
from pathlib import Path

SESSION = 1800              # seconds of the game's time
LONGEST = 25                # real seconds of one session
OUTPUT = 4_000_000          # bytes of it that are read
LEAST = 60                  # seconds of the game's time, or something holds it up
CHECKS = {"ASAN_OPTIONS": "halt_on_error=0:detect_leaks=0:detect_stack_use_after_return=0:handle_sigfpe=0",
          "UBSAN_OPTIONS": "print_stacktrace=0"}
SOURCE = re.compile(r"#\d+ 0x\w+ in .*?/apps/plugins/\w+/(\S+:\d+)")


def report(text: str) -> tuple[str, str]:
    """What kind of fault AddressSanitizer's report TEXT is about, and where"""
    kind = re.match(r"\S+", text)[0]
    if re.search(r"^WRITE of|caused by a WRITE|^==\d+==The signal", text, re.M) or \
            "READ of" not in text:
        access = "write" if re.search(r"^WRITE of|caused by a WRITE", text, re.M) else "crash"
    else:
        access = "read"
    if kind == "SEGV":
        access = "crash"
    stack = text.split("\n\n")[0]
    places = [p for p in SOURCE.findall(stack) if not p.startswith("tests/")]
    near = re.search(r"located \d+ bytes \w+ (?:global variable '\w+'|\d+-byte region)", text) or \
        re.search(r"'\w+' \(line \d+\) <== Memory access.*", text)
    where = " < ".join(places[:3]) or "?"
    return access, f"{kind} at {where}{', ' + near[0] if near else ''}"


def faults(output: str) -> Counter:
    found = Counter()
    for text in output.split("ERROR: AddressSanitizer: ")[1:]:
        found[report(text)] += 1
    for place, what in re.findall(r"/apps/plugins/\w+/(\S+?:\d+):\d+: runtime error: (.*)", output):
        found["array", f"{re.sub(r'index -?[0-9]+', 'index', what)} at {place}"] += 1
    return found


def main() -> int:
    name, game, seconds, *data = sys.argv[1:]
    folder = Path(game).resolve().parent
    save = folder / "save"
    save.unlink(missing_ok=True)
    shutil.rmtree(folder / "files", ignore_errors=True)     # what a Pokitto game wrote
    found, sessions, played, begun = Counter(), 0, 0, time.monotonic()
    while not sessions or time.monotonic() - begun < float(seconds):
        sessions += 1
        log = folder / "session.txt"
        with log.open("wb") as out:
            done = subprocess.run(["timeout", "-k", "5", str(min(LONGEST, max(1, float(seconds)))),
                            game, str(sessions), str(SESSION), str(save), *data],
                           stdout=out, stderr=out, env=CHECKS, check=False, cwd=folder)
        with log.open(errors="replace") as text:
            output = text.read(OUTPUT)
            rest = text.read()[-100:]
        found += faults(output)
        if end := re.search(r"HOST END after (\d+) s", output[-100:] + rest):
            played += int(end[1])
        if done.returncode not in (0, 1, 124, 137, -9) and "AddressSanitizer" not in output:
            found["crash", f"exit status {done.returncode}, {output.strip()[-200:]}"] += 1
    lines = [f"{access:<6}{what} ({count} times)"
             for (access, what), count in sorted(found.items())]
    (folder / "faults.txt").write_text("".join(f"{line}\n" for line in lines))
    bad = [line for line in lines if line.startswith(("write", "crash"))]
    if bad:
        print("".join(f"{name}: {line}\n" for line in bad), end="", flush=True)
    if played < min(LEAST, float(seconds)):
        print(f"{name}: stood still: {played} s of play in {sessions} sessions", flush=True)
        return 1
    if lines and not bad:
        print(f"{name}: {len(lines)} other faults, first {lines[0]}", flush=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
