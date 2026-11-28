#!/bin/sh
# Build a bootable disk image for the UEFI x86-64 target: an MBR disk with
# one FAT32 partition holding EFI/BOOT/BOOTX64.EFI, .rockbox and music.
# The image can be written to a USB stick or booted in QEMU (run-qemu.sh).
#
# usage: mkdisk.sh <rockbox.efi> <rockbox-full.zip> <out.img> [music files...]
#
# Needs mkfs.vfat (dosfstools), mtools, unzip and python3.
set -e

if [ $# -lt 3 ]; then
    echo "usage: $0 <rockbox.efi> <rockbox-full.zip> <out.img> [music files...]"
    exit 1
fi

EFI=$(realpath "$1"); ZIP=$(realpath "$2"); OUT=$3; shift 3
SIZE_MB=${SIZE_MB:-256}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

dd if=/dev/zero of="$T/part.img" bs=1M count=$((SIZE_MB - 1)) status=none
mkfs.vfat -F 32 -n ROCKBOX "$T/part.img" >/dev/null
export MTOOLS_SKIP_CHECK=1
mmd -i "$T/part.img" ::/EFI ::/EFI/BOOT ::/Music
mcopy -i "$T/part.img" "$EFI" ::/EFI/BOOT/BOOTX64.EFI
(cd "$T" && unzip -q "$ZIP")
mcopy -s -i "$T/part.img" "$T/.rockbox" ::/
for f in "$@"; do
    mcopy -i "$T/part.img" "$f" ::/Music/
done

# MBR with one bootable FAT32 (LBA) partition starting at 1MiB
python3 - "$T/mbr.bin" "$SIZE_MB" <<'PY'
import struct, sys
out, size_mb = sys.argv[1], int(sys.argv[2])
start = 2048
count = (size_mb - 1) * 2048
mbr = bytearray(512)
mbr[446:462] = struct.pack('<B3sB3sII', 0x80, b'\xfe\xff\xff', 0x0c,
                           b'\xfe\xff\xff', start, count)
mbr[510:512] = b'\x55\xaa'
open(out, 'wb').write(mbr + bytes(start * 512 - 512))
PY
cat "$T/mbr.bin" "$T/part.img" > "$OUT"
echo "Created $OUT"
