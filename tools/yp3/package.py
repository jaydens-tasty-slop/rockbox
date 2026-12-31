#!/usr/bin/env python3
"""Place rockbox.elf into a full 2 MiB flash image (YP3), or make the FIRM
partition alone (YP4, M7, D30).

    package.py [--board yp3] ELF BASE.bin OUT.bin
    package.py --board yp4|m7|d30 ELF FIRM.bin [CODECS.flash]

YP3 (SL6801): BASE is a full flash image of the player (2 MiB of 0xFF will
do); its bootloader [0, 0xE000) and settings [0x1FC000, 2M) are kept
byte-for-byte.
The release region starts erased, from 0xE000 to the end of the XIP codecs:
Rockbox, then those (placed by the caller). Where they are the ELF says
(__xip_codec_area and __xip_codec_area_end, from the player's config).

Layout contract with the player's bootloader (the partition table at 0xD000
is left untouched, its FIRM entry points at 0xE000):
  * a FIRM header from its documented fields (firm_header());
  * sections are placed at LMA - 0xC00000 (XIP alias), inside the FIRM span;
  * the first (__yp3_early_code_end - .text) bytes of .text are copied to
    0xE430: the bootloader copies [0xE430, 0xF430) to SRAM 0x804c00 and calls
    0x804c01, which arms recovery and sets up XIP before jumping to flash.
The bootloader checks neither the header's CRC nor the partition table's
FIRM CRC (left stale, so its sector is never written).

YP4, M7, D30 (SL6806): FIRM.bin is written at the board's FIRM partition (YP4
and D30 NOR 0x10000, M7 0xc000), the one its boot loader starts; everything else on
the NOR is left as it is. Its header is the one above, then a 0x400-byte
vector area (zeros), then the first 0x1000 bytes of .text at FIRM+0x430 (the
boot loader copies them to SRAM 0x804c00 and calls 0x804c01), erased bytes
up to FIRM+0x2000, where the XIP code starts (sections at LMA - 0xC00000 -
FIRM in the file; the ELF must be the board's build). It must end below NOR
0x3F9000 (the partitions kept above).

The cross tools are $TC followed by their name (default arm-none-eabi-, from
PATH), as in rockslop's mkpkg.py.
"""
import argparse, binascii, os, struct, subprocess, sys, tempfile
from pathlib import Path

TC = os.environ.get("TC", "arm-none-eabi-")     # prefix: f"{TC}objcopy"
IMAGE_SIZE = 2 * 1024 * 1024
XIP_ALIAS = 0xC00000
COPY_OFFSET, COPY_MAX = 0xE430, 0x1000
COPY_DEST = 0x804C00
FIRM_START, FIRM_END = 0xE000, 0xE000 + 0x192B18
HEADER = 0x30
LOADED = (".text", ".vectors", ".data")
OPTIONAL = (".text_rest",)  # code beside functions app.lds puts in SRAM
VECTORS = 0x400             # vector area between the header and the prefix
# SL6806: each board's FIRM partition; XIP code 8 KiB on; below the
# language slot at 0x3E0000
SL6806_FIRM = {"yp4": 0x10000, "m7": 0xC000, "d30": 0x10000}
SL6806_XIP, SL6806_END = 0x2000, 0x3E0000


def sections(elf):
    """The sections with contents that load: {name: (size, vma, lma)}"""
    out = subprocess.check_output([f"{TC}objdump", "-h", elf], text=True)
    rows, row = {}, None
    for line in out.splitlines():
        f = line.split()
        if len(f) >= 7 and f[0].isdigit():
            row = f
        elif row and "LOAD" in line and "CONTENTS" in line:
            rows[row[1]] = (int(row[2], 16), int(row[3], 16), int(row[4], 16))
            row = None
        else:
            row = None
    return rows


def symbol(elf, name):
    for line in subprocess.check_output([f"{TC}nm", elf], text=True).splitlines():
        f = line.split()
        if f[-1] == name:
            return int(f[0], 16)
    raise SystemExit(f"missing symbol {name}")


def firm_header(img, firm=FIRM_START):
    """FIRM header: its size, the prefix's destination, entry (Thumb) and
    length, and CRC-16/CCITT (init 0xFFFF) of the 0x1000 bytes after it;
    the other fields stay 0"""
    hdr = bytearray(HEADER)
    crc = binascii.crc_hqx(img[firm + HEADER:firm + HEADER + COPY_MAX], 0xFFFF)
    struct.pack_into("<I", hdr, 0x00, HEADER)
    struct.pack_into("<IIII", hdr, 0x10, COPY_DEST, COPY_DEST | 1, COPY_MAX, crc)
    return hdr


def loaded(elf):
    """The loaded sections: {name: (size, vma, lma, bytes)}"""
    rows = sections(elf)
    if not set(LOADED) <= set(rows) <= set(LOADED + OPTIONAL):
        raise SystemExit(f"expected sections {LOADED} (and {OPTIONAL}), got {sorted(rows)}")
    out = {}
    with tempfile.TemporaryDirectory() as tmp:
        for name, (size, vma, lma) in rows.items():
            raw = Path(tmp) / "s.bin"
            subprocess.check_call([f"{TC}objcopy", "-O", "binary", "-j", name, elf, raw])
            data = raw.read_bytes()
            if len(data) != size:
                raise SystemExit(f"{name}: objcopy size mismatch")
            out[name] = (size, vma, lma, data)
    return out


def package(elf, base, out):
    img = bytearray(Path(base).read_bytes())
    if len(img) != IMAGE_SIZE:
        raise SystemExit("base image must be 2 MiB")
    release_end = symbol(elf, "__xip_codec_area_end") - XIP_ALIAS
    img[FIRM_START:release_end] = b"\xff" * (release_end - FIRM_START)
    rows = loaded(elf)
    for name, (size, vma, lma, data) in rows.items():
        start = lma - XIP_ALIAS
        if start < 0x10000 or start + size > FIRM_END:
            raise SystemExit(f"{name} [{start:#x}+{size:#x}] outside FIRM span")
        img[start:start + size] = data
    text_size, text_vma, text_lma, _ = rows[".text"]
    copy = symbol(elf, "__yp3_early_code_end") - text_vma
    if not 0 < copy <= COPY_MAX:
        raise SystemExit(f"early prefix size {copy:#x} out of range")
    start = text_lma - XIP_ALIAS
    img[COPY_OFFSET:COPY_OFFSET + copy] = img[start:start + copy]
    img[FIRM_START:FIRM_START + HEADER] = firm_header(img)
    Path(out).write_bytes(img)
    end = max(lma - XIP_ALIAS + size for size, vma, lma, _ in rows.values())
    print(f"{out}: text {text_size // 1024} KiB, image end {end:#x}, prefix {copy} B")


def package_sl6806(board, elf, out, codecs=None):
    """FIRM.bin: byte 0 at the board's FIRM; with CODECS, also the codecs
    run from flash, in their area (erased bytes before it)"""
    firm = SL6806_FIRM[board]
    xip = firm + SL6806_XIP
    rows = loaded(elf)
    end = max(lma - XIP_ALIAS + size for size, vma, lma, _ in rows.values())
    if end > SL6806_END:
        raise SystemExit(f"image ends at {end:#x}, past {SL6806_END:#x}")
    text_size, text_vma, text_lma, _ = rows[".text"]
    if text_lma - XIP_ALIAS != xip:
        raise SystemExit(f".text at NOR {text_lma - XIP_ALIAS:#x}, not {xip:#x}: "
                         f"not a {board} build")
    blob = bytearray(b"\xff" * (end - firm))
    blob[HEADER:HEADER + VECTORS] = bytes(VECTORS)
    for name, (size, vma, lma, data) in rows.items():
        start = lma - XIP_ALIAS
        if start < xip:
            raise SystemExit(f"{name} [{start:#x}+{size:#x}] below the XIP code")
        blob[start - firm:start - firm + size] = data
    copy = min(COPY_MAX, text_size)
    prefix = HEADER + VECTORS
    blob[prefix:prefix + copy] = blob[SL6806_XIP:SL6806_XIP + copy]
    blob[0:HEADER] = firm_header(blob, 0)
    if codecs:
        area = symbol(elf, "__xip_codec_area") - XIP_ALIAS
        area_end = symbol(elf, "__xip_codec_area_end") - XIP_ALIAS
        data = Path(codecs).read_bytes()
        if end > area or area + len(data) > area_end:
            raise SystemExit(f"codecs [{area:#x}+{len(data):#x}] don't fit between the "
                             f"image's end {end:#x} and {area_end:#x}")
        blob += b"\xff" * (area - firm - len(blob)) + data
    Path(out).write_bytes(blob)
    print(f"{out}: text {text_size // 1024} KiB at NOR {xip:#x}, "
          f"image end {end:#x}, prefix {copy} B")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(usage=__doc__)
    ap.add_argument("--board", choices=("yp3", *SL6806_FIRM), default="yp3")
    ap.add_argument("files", nargs="+")
    args = ap.parse_args()
    if args.board in SL6806_FIRM:
        if len(args.files) not in (2, 3):
            sys.exit(__doc__)
        package_sl6806(args.board, *args.files)
    else:
        if len(args.files) != 3:
            sys.exit(__doc__)
        package(*args.files)
