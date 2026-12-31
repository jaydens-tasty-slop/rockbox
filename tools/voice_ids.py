#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Do a voice file and a build belong together?

  tools/voice_ids.py VOICE_FILE BUILD     fails if they don't
  tools/voice_ids.py --stamp IDS VOICE_FILE

The core speaks clip number N for text number N, so a voice file with other
ids says wrong words, also if it has as many. So voice.pl puts a
hash of the names, in their order, at the end of a voice file that has the
plugins' words (HAVE_SPOKEN_WORDS), and the CRC of its header and index. At the
end, so that a file that was cut short has none. The core compares both when it
opens the file (voicefile_fits() in apps/talk.c), and this when it is packed. BUILD is the
build's lang_enum.h, or the rockbox-info.txt of its card. For a build without
those words this has nothing to say.
"""
import pathlib
import re
import struct
import sys
import zlib

MARK = b"VoiceIDs"
HEADER = struct.Struct(">5I")       # struct voicefile_header in apps/talk.c
OURS = "VOICE_APPS_"


def ending(data, names_hash):
    """What the file has at its end: MARK, the ids, its header and index"""
    clips = sum(HEADER.unpack_from(data)[3:])
    index = data[:HEADER.size + 8 * clips]
    return MARK + struct.pack(">2I", names_hash, zlib.crc32(index))


def hash_of(names):
    return zlib.crc32("".join(f"{name}\n" for name in names).encode())


def names_in(path):
    """The ids of a lang_enum.h, or of voice.pl's list (id: NAME)"""
    text = path.read_text(encoding="utf-8", errors="replace")
    listed = re.findall(r"^id: (\S+)", text, re.M)
    return listed or re.findall(r"^    (\w+), /\* (?:0x)?[0-9a-f]+ \*/$",
                                text, re.M)


def wanted_by(build):
    """(hash or None, (clips of texts, clips of speech only) or None)"""
    if build.name == "rockbox-info.txt":
        found = re.search(r"^Voice IDs: 0x([0-9a-f]+)", build.read_text(),
                          re.M)
        return (int(found.group(1), 16) if found else None), None
    names = names_in(build)
    if not names:
        sys.exit(f"{build}: no ids in it")
    if not any(name.startswith(OURS) for name in names):
        return None, None
    spoken = sum(name.startswith("VOICE_") for name in names)
    return hash_of(names), (len(names) - spoken, spoken)


def check(voice, build):
    wanted, counts = wanted_by(build)
    if wanted is None:
        return
    data = voice.read_bytes()
    if len(data) < HEADER.size:
        sys.exit(f"{voice}: not a voice file")
    has = HEADER.unpack_from(data)[3:]
    if counts and has != counts:
        sys.exit(f"{voice} isn't for this build: it has {has[0]} + {has[1]}"
                 f" clips, not {counts[0]} + {counts[1]}. Make it again")
    mark = ending(data, wanted)
    if data[-16:-8] != MARK:
        sys.exit(f"{voice} doesn't say which ids it has, or it was cut short:"
                 " make it again")
    if data[-4:] != mark[-4:]:
        sys.exit(f"{voice} is damaged: its start and end are of two files")
    if data[-16:] != mark:
        sys.exit(f"{voice} isn't for this build: its clips are other ones, or"
                 " in another order, and it would say wrong words."
                 " Make it again")


def stamp(ids, voice):
    names = names_in(ids)
    if any(name.startswith(OURS) for name in names):
        mark = ending(voice.read_bytes(), hash_of(names))
        with voice.open("ab") as file:
            file.write(mark)


def main():
    arguments = sys.argv[1:]
    if len(arguments) == 3 and arguments[0] == "--stamp":
        stamp(*map(pathlib.Path, arguments[1:]))
    elif len(arguments) == 2:
        check(*map(pathlib.Path, arguments))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
