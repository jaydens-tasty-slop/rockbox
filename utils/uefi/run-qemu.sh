#!/bin/sh
# Boot a disk image made by mkdisk.sh in QEMU with OVMF firmware and an
# Intel HD Audio controller.
#
# usage: run-qemu.sh <disk.img> [extra qemu args...]
#
# OVMF is looked up in the usual distribution locations; set OVMF_CODE and
# OVMF_VARS to override.
set -e

if [ $# -lt 1 ]; then
    echo "usage: $0 <disk.img> [extra qemu args...]"
    exit 1
fi
DISK=$1; shift

for d in /usr/share/OVMF /usr/share/edk2/ovmf /usr/share/edk2/x64 /usr/share/qemu; do
    [ -z "$OVMF_CODE" ] && [ -f $d/OVMF_CODE_4M.fd ] && OVMF_CODE=$d/OVMF_CODE_4M.fd && OVMF_VARS=$d/OVMF_VARS_4M.fd
    [ -z "$OVMF_CODE" ] && [ -f $d/OVMF_CODE.fd ] && OVMF_CODE=$d/OVMF_CODE.fd && OVMF_VARS=$d/OVMF_VARS.fd
done
if [ -z "$OVMF_CODE" ]; then
    echo "OVMF not found; set OVMF_CODE and OVMF_VARS"
    exit 1
fi

VARS=$(mktemp)
trap 'rm -f "$VARS"' EXIT
cp "$OVMF_VARS" "$VARS"

ACCEL=""
[ -w /dev/kvm ] && ACCEL="-accel kvm"

exec qemu-system-x86_64 $ACCEL -machine q35 -m 1G \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive if=pflash,format=raw,file="$VARS" \
    -drive format=raw,file="$DISK" \
    -device intel-hda -device hda-output \
    -serial stdio -net none "$@"
