#!/bin/sh
# Convert a fixed-address x86-64 ELF into a UEFI application (PE32+).
# Relocations are stripped, so firmware loads it at its link address.
# The image must be linked one page above its base, leaving room for the
# PE headers.
# usage: mkuefi.sh <input.elf> <output.efi>
set -e
OBJCOPY=${OC:-objcopy}
first=$(readelf -lW "$1" | awk '/LOAD/ {print $3; exit}')
base=$(printf '0x%x' $((first - 0x1000)))
$OBJCOPY -O pei-x86-64 --subsystem efi-app --image-base "$base" \
    --file-alignment 0x200 --section-alignment 0x1000 "$1" "$2"
