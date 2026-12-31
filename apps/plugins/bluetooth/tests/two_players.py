#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Plays Pong, Chessbox and Rocktochat between two players and lets Rockie
Talkie measure itself, by injected keys. Every step waits for its line in the
players' logs (ui_log() in a dev build), so nothing depends on the timing.

  two_players.py pong|chess|chat|talkie... --real CALLER ANSWERER
      two real players with dev builds that have HAVE_BT_LINK, over their dev
      shells: `ARB PLAYER sh LINE`, ARB from $ARB. E.g. --real yp3 ts28.
      For talkie the build needs -DTALKIE_TEST=1, too.
  two_players.py ... --sim CALLER_DIR ANSWERER_DIR --hci PORT1 PORT2
      two simulators (AUTOROCK defined empty, installed) that sit on
      `arb bt-peer players --hci 127.0.0.1:PORT1 127.0.0.1:PORT2`, which this
      starts; without --hci they find each other by files.

The first player calls and starts the match. Exit 0: all passed. The logs of
both are in --out, one file for each game."""
import argparse
import os
import re
import shlex
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROCKS = {"pong": "bluetooth/btpong", "chess": "games/chessbox", "chat": "bluetooth/rocktochat",
         "talkie": "bluetooth/bttalkie"}
# Scholar's mate, whoever is white
MATE = ["e2e4", "e7e5", "f1c4", "b8c6", "d1h5", "g8f6", "h5f7"]


class Failed(Exception):
    pass


class Player:
    """What both kinds have: lines of the log, waited for one after the other"""

    def __init__(self, label, touch, out):
        self.label, self.touch, self.out = label, touch, out
        self.lines, self.read_to = [], 0
        self.log = None

    def begin(self, game):
        self.lines, self.read_to = [], 0
        self.log = open(self.out / f"{game}-{self.label}.log", "w")

    def note(self, line):
        self.lines.append(line)
        print(f"{time.time():.2f} {line}", file=self.log, flush=True)

    def wait(self, pattern, seconds=30, keep=False):
        """The next line that matches; those before it are done with, unless
        KEEP"""
        end = time.time() + seconds
        at = self.read_to
        while True:
            self.fetch()
            for i in range(at, len(self.lines)):
                found = re.search(pattern, self.lines[i])
                if found:
                    if not keep:
                        self.read_to = i + 1
                    return found
            at = len(self.lines)
            if time.time() > end:
                raise Failed(f"{self.label}: no \"{pattern}\" within {seconds} s; "
                             f"last: {self.lines[-3:]}")
            time.sleep(0.1)

    def has(self, pattern):
        self.fetch()
        return any(re.search(pattern, line) for line in self.lines)

    def last(self, pattern):
        self.fetch()
        return next((m for line in reversed(self.lines)
                     if (m := re.search(pattern, line))), None)


class RealPlayer(Player):
    def __init__(self, name, out):
        super().__init__(name, name == "ts28", out)
        self.arb = shlex.split(os.environ.get("ARB", "arb"))
        self.next = 1

    def shell(self, line, timeout=30):
        done = subprocess.run([*self.arb, self.label, "sh", line], capture_output=True,
                              text=True, timeout=timeout)
        if done.returncode:
            raise Failed(f"{self.label}: `{line}`: {(done.stdout + done.stderr)[-300:]}")
        return done.stdout

    def fetch(self):
        text = self.shell(f"msgs {self.next - 1}")
        for number, line in re.findall(r"msg (\d+) (.*)", text):
            self.next = int(number) + 1
            self.note(line.strip())
        if lost := re.search(r"msgs lost (\d+)", text):
            self.note(f"({lost[1]} messages lost)")

    def begin(self, game):
        super().begin(game)
        if m := re.search(r"msgs next (\d+)", self.shell("msgs 99999999")):
            self.next = int(m[1])
        self.shell("bt stack on")
        self.shell(f"run /.rockbox/rocks/{ROCKS[game]}.rock")

    def keys(self, script):
        self.shell(f"keys {script}", 60)

    def end(self):
        # Home; an app that asks first gets its Yes
        for script in ("B+" if self.touch else "UL", "500 S"):
            if self.has(r"^app leave"):
                break
            self.keys(script)
            time.sleep(1)
        left = self.has(r"^app leave")
        self.log.close()
        if not left:
            raise Failed(f"{self.label}: the game doesn't close")


class SimPlayer(Player):
    KEYS = {"U": 0x40000052, "D": 0x40000051, "L": 0x40000050, "R": 0x4000004F, "S": 13,
            "B": 8, "M": ord("m")}

    def __init__(self, label, folder, out, environment):
        super().__init__(label, "ts28" in folder.name, out)
        self.folder, self.environment = folder.resolve(), environment

    def begin(self, game):
        super().begin(game)
        place = self.out / self.label
        place.mkdir(exist_ok=True)
        subprocess.run(["cp", "-r", "--reflink=auto", "--update", str(self.folder / "simdisk"),
                        str(self.folder / "rockboxui"), str(place)], check=True)
        rocks = place / "simdisk/.rockbox/rocks"
        (rocks / "apps").mkdir(exist_ok=True)
        (rocks / "apps/autostart.rock").write_bytes(
            (self.folder / f"apps/plugins/bluetooth/{Path(ROCKS[game]).name}.rock").read_bytes())
        for old in place.glob("simdisk/.rockbox/bluetooth.dat"):
            old.unlink()
        config = place / "simdisk/.rockbox/config.cfg"
        kept = config.read_text().splitlines() if config.exists() else []
        config.write_text("\n".join([*(k for k in kept if not k.startswith("bluetooth:")),
                                      "bluetooth: on", ""]))
        fifo = place / "keys"
        fifo.unlink(missing_ok=True)
        os.mkfifo(fifo)
        self.output = open(place / "output", "w+")
        self.process = subprocess.Popen(
            ["./rockboxui"], cwd=place, stdout=self.output, stderr=subprocess.STDOUT,
            env=os.environ | self.environment | {
                "SDL_VIDEODRIVER": "offscreen", "SDL_AUDIODRIVER": "dummy",
                "LD_PRELOAD": f"{self.out}/simlive.so:{self.out}/simsound.so",
                "SIMLIVE": str(fifo)})
        self.fifo = open(fifo, "w")
        self.reader = open(place / "output", errors="replace")
        self.part = ""

    def fetch(self):
        if self.process.poll() is not None:
            raise Failed(f"{self.label}: the simulator ended ({self.process.returncode})")
        self.part += self.reader.read()
        *whole, self.part = self.part.split("\n")
        for line in whole:
            if line.startswith("app: "):
                self.note("app " + line[5:])

    def send(self, *lines):
        self.fifo.write("".join(line + "\n" for line in lines))
        self.fifo.flush()

    def keys(self, script):
        """A dev shell's key script (firmware/devlog.c)"""
        for token in script.split():
            if token.isdigit():
                time.sleep(int(token) / 1000)
                continue
            what = token.rstrip("+*~")
            held = {"": 0.15, "*": 1.2, "~": 0.125}.get(token[len(what):],
                                                       float(token.count("+")))
            if what[0] == "@":
                points = [tuple(map(int, p.split(":"))) for p in what[1:].split(">")]
                self.send("D %d %d" % points[0])
                for i in range(1, 11):
                    time.sleep(held / 10)
                    at = (len(points) - 1) * i / 10
                    a = points[min(int(at), len(points) - 1)]
                    b = points[min(int(at) + 1, len(points) - 1)]
                    x, y = (round(p + (q - p) * (at % 1)) for p, q in zip(a, b))
                    if len(points) > 1:
                        self.send(f"M {x} {y}")
                self.send("U %d %d" % points[-1])
            else:
                self.send(*(f"d {self.KEYS[c]}" for c in what))
                time.sleep(held)
                self.send(*(f"u {self.KEYS[c]}" for c in what))
            time.sleep(0.2)

    def end(self):
        self.send(f"d {0x4000003E}", f"u {0x4000003E}")     # F5: a screenshot
        time.sleep(0.5)
        self.send("q")
        try:
            self.process.wait(10)
        except subprocess.TimeoutExpired:
            self.process.kill()
        self.log.close()


def meet(caller, answerer, starts_at_once=False):
    """From both lobbies into the match"""
    for player in (caller, answerer):
        player.wait(r"screen lobby")
    caller.wait(r"mp: found [1-9]", 60)
    time.sleep(1)
    caller.keys("S")
    if not starts_at_once:
        caller.wait(r"mp: state 3", 30)
        time.sleep(0.5)
        caller.keys("S")
    for player in (caller, answerer):
        player.wait(r"mp: match with", 30)
    time.sleep(1)


def pong(caller, answerer):
    meet(caller, answerer)
    started = time.time()
    sweep = 0
    while not (caller.has("mp: result") and answerer.has("mp: result")):
        if time.time() - started > 300:
            raise Failed("no result after 300 s")
        # to a corner and back, so that some balls are hit and some missed
        sweep += 1
        caller.keys("L 300 R R" if sweep % 2 else "R 300 L L")
        answerer.keys("@60:290>200:290" if answerer.touch else "L R")
    results = [p.last(r'mp: result "(.*)" "(\d+) : (\d+)"') for p in (caller, answerer)]
    if None in results:
        raise Failed("a result without points")
    a, b = results
    if (a[2], a[3]) != (b[3], b[2]) or {a[1], b[1]} != {"You won!", "You lost"}:
        raise Failed(f"the two disagree: {a[0]} / {b[0]}")
    return f"{a[2]} : {a[3]}"


def chess(caller, answerer):
    meet(caller, answerer)
    sides, cursor = {}, {}
    for player in (caller, answerer):
        side = int(player.last(r"chess: my side (\d)")[1])
        sides[side] = player
        cursor[side] = (4, 1) if side == 0 else (4, 6)
    if len(sides) != 2:
        raise Failed("both have the same side")

    def choose(side, square):
        player = sides[side]
        file, rank = ord(square[0]) - ord("a"), int(square[1]) - 1
        if player.touch:
            x, y, cell = map(int, player.last(r"board: at (\d+),(\d+), squares of (\d+)").groups())
            column, row = (file, 7 - rank) if side == 0 else (7 - file, rank)
            player.keys(f"@{x + column * cell + cell // 2}:{y + row * cell + cell // 2}")
            return
        right, up = file - cursor[side][0], rank - cursor[side][1]
        if side == 1:
            right, up = -right, -up
        steps = ["R" if right > 0 else "L"] * abs(right) + ["U" if up > 0 else "D"] * abs(up)
        player.keys(" ".join([*steps, "S"]))
        cursor[side] = (file, rank)

    for number, move in enumerate(MATE):
        side = number % 2
        choose(side, move[:2])
        choose(side, move[2:])
        for player in (sides[side], sides[1 - side]):
            player.wait(rf"chess: move {move} by {side}", 15)
    white = sides[0].wait(r'mp: result "(.*)" "(.*)"', 20)
    black = sides[1].wait(r'mp: result "(.*)" "(.*)"', 20)
    if caller.has("not taken") or answerer.has("not taken"):
        raise Failed("a message was refused")
    return f"{len(MATE)} moves; white: {white[1]}, black: {black[1]} ({black[2]})"


def chat(caller, answerer, notes=3):
    meet(caller, answerer, starts_at_once=True)
    for number in range(notes):
        for player, other in ((caller, answerer), (answerer, caller)):
            if player.touch:
                player.keys("@120:295")                     # New note
                player.wait("screen write", 10)
                player.keys("500 " + ("@60:100>180:140>60:180+", "@60:180>120:90>180:180+",
                                      "@180:100>60:100>60:180>180:180+")[number % 3])
                player.keys("@214:295")                     # the tick: Send
            else:
                player.keys("S")
                player.wait("screen write", 10)
                # pen down, a line, pen up; held: the tools, with Send chosen
                player.keys("300 S " + ("R+ D~ D~ L+", "U+ R+", "D+ L+")[number % 3] + " S S* 300 S")
            mine = player.wait(r"chat: note sent, sum (\w+)", 15)[1]
            theirs = other.wait(r"chat: note came, sum (\w+)", 15)[1]
            if mine != theirs:
                raise Failed(f"note {number + 1} of {player.label} came as another")
            time.sleep(0.5)
    return f"{2 * notes} notes, each the same on both"


def talkie(caller, answerer):
    meet(caller, answerer, starts_at_once=True)
    for player in (caller, answerer):
        player.wait("talk test: done", 120, keep=True)
    lines, problems = [], []
    for player in (caller, answerer):
        for line in player.lines:
            if re.search(r"talk test: (total|load)", line):
                lines.append(f"  {player.label}: {line.split('talk test: ')[1]}")
    for player, other in ((caller, answerer), (answerer, caller)):
        came = player.last(r"total: .*?(\d+)(?: of \d+)? tones")
        played = player.last(r"total: played (\d+)")
        sent = other.last(r"total: sent (\d+)")
        if not came or int(came[1]) == 0:
            problems.append(f"{player.label} heard no tone")
        if not played or not sent or int(played[1]) < 0.8 * int(sent[1]):
            problems.append(f"{player.label} played {played and played[1]} of the "
                            f"{sent and sent[1]} packets sent")
    if problems:
        raise Failed("; ".join(problems) + "\n" + "\n".join(lines))
    return "measured\n" + "\n".join(lines)


GAMES = {"pong": pong, "chess": chess, "chat": chat, "talkie": talkie}


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("games", nargs="+", choices=GAMES)
    kind = parser.add_mutually_exclusive_group(required=True)
    kind.add_argument("--real", nargs=2, metavar=("CALLER", "ANSWERER"))
    kind.add_argument("--sim", nargs=2, type=Path, metavar=("CALLER", "ANSWERER"))
    parser.add_argument("--hci", nargs=2, type=int, metavar="PORT")
    parser.add_argument("--out", type=Path, default=Path("two-players"))
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    radio, failures = None, 0
    if args.real:
        players = [RealPlayer(name, out) for name in args.real]
    else:
        flags = subprocess.run(["sdl2-config", "--cflags"], capture_output=True, text=True,
                               check=True).stdout.split()
        for name in ("simlive", "simsound"):
            subprocess.run(["gcc", "-shared", "-fPIC", "-O2", *flags, str(HERE / f"{name}.c"),
                            "-o", str(out / f"{name}.so"), "-ldl", "-lpthread"], check=True)
        players = []
        for i, folder in enumerate(args.sim):
            environment = {"ROCKBOX_LINK_NAME": f"Player {i + 1}", "ROCKBOX_LINK_DIR": f"{out}/link"}
            if args.hci:
                environment["ROCKBOX_BT_HCI"] = f"127.0.0.1:{args.hci[i]}"
            players.append(SimPlayer(f"{i + 1}-{folder.name}", folder, out, environment))
        (out / "link").mkdir(exist_ok=True)
    for game in args.games:
        if args.sim and args.hci:
            radio = subprocess.Popen(
                [*shlex.split(os.environ.get("ARB", "arb")), "bt-peer", "players", "--hci",
                 *(f"127.0.0.1:{p}" for p in args.hci), "--out", str(out / f"radio-{game}")],
                stdout=open(out / f"radio-{game}.txt", "w"), stderr=subprocess.STDOUT)
            time.sleep(4)
        started, problem = time.time(), None
        try:
            for player in players:
                player.begin(game)
            told = GAMES[game](*players)
        except (Failed, subprocess.TimeoutExpired) as error:
            problem = str(error)
        for player in players:
            try:
                player.end()
            except (Failed, subprocess.TimeoutExpired, OSError) as error:
                problem = problem or str(error)
        if radio:
            radio.terminate()
            radio.wait()
        failures += problem is not None
        print(f"{game}: {'FAIL' if problem else 'PASS'} in {time.time() - started:.0f} s: "
              f"{problem or told}", flush=True)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
