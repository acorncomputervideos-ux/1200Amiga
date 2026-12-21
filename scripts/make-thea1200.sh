#!/usr/bin/env bash
# Pi4000: everything for a USB stick that starts the THEA1200 kernel from
# memory, without writing to the machine (docs/THEA1200.md).
#
#   scripts/make-thea1200.sh [folder]              default: work/out/thea1200
#   ONLY_DISK=1 ...                                only the disk image (QEMU test)
#   CONTENT=folder ...                             copied to the data partition
#
# Result: pi4000.img  Android boot image, the format the THEA1200's U-Boot starts
#         disk.img    64 MB disk image that takes the SD card's place in memory
# Needs mtools and parted.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$ROOT/work/out/thea1200}"; B="$ROOT/work/build"
mkdir -p "$OUT"

# MBR: a small partition 1, as Pi4000 looks for its data on partition 2
IMG="$OUT/disk.img"; rm -f "$IMG"
truncate -s 64M "$IMG"
parted -s "$IMG" mklabel msdos mkpart primary fat32 1MiB 3MiB mkpart primary fat32 3MiB 100% 2> >(grep -v udevadm >&2)
printf PI4K | dd of="$IMG" bs=1 seek=440 conv=notrunc status=none     # how the kernel knows it (bm_sd.c)
P2="$IMG@@$((3 * 1048576))"
mformat -i "$P2" -F -T $((61 * 2048)) -c 1 -v PI4000-DATA -h 255 -s 63 ::
mmd -i "$P2" ::amiga ::amiga/adf ::amiga/hdf ::amiga/rom ::amiga/config
if [[ -n "${CONTENT:-}" ]]; then mcopy -s -i "$P2" "$CONTENT"/* ::; fi
echo "Written: $IMG"
[[ -n "${ONLY_DISK:-}" ]] && exit 0

[[ -f "$B/Emu68-pih6.img" ]] || PI=h6 bash "$ROOT/scripts/build-kernel.sh"
python3 "$ROOT/tools/h6_bootimg.py" "$B/Emu68-pih6.img" "$B/initramfs" "$OUT/pi4000.img"
