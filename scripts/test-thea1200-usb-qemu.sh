#!/usr/bin/env bash
# Pi4000: the THEA1200 kernel's USB in QEMU (docs/THEA1200.md).
#
#   scripts/test-thea1200-usb-qemu.sh [folder]     default: work/out/thea1200-usb
#   CASES="xhci plug" ...                          only these; tools/h6_usb_qemu.py lists them
#   ROM=kick31.rom ...                             your own Kickstart on the stick
#
# Needs qemu-system-arm, dtc, mtools, parted, fsck.fat (dosfstools).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; B="$ROOT/work/build"
OUT="${1:-$ROOT/work/out/thea1200-usb}"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$OUT"
echo "Building the QEMU variant of the kernel ..."
PI=h6-qemu bash "$ROOT/scripts/build-kernel.sh" > "$T/log" 2>&1 || { tail -30 "$T/log" >&2; exit 1; }

stick() {   # an ordinary stick: one FAT32 partition
    truncate -s 128M "$1"
    parted -s "$1" mklabel msdos mkpart primary fat32 1MiB 100% 2> >(grep -v udevadm >&2)
    mformat -i "$1@@1M" -F -T $((127 * 2048)) -c 2 -v STICK -h 255 -s 63 ::
}
stick "$T/plain.img"
echo hello > "$T/hello.txt"; mcopy -i "$T/plain.img@@1M" "$T/hello.txt" ::
stick "$T/stick.img"
mmd -i "$T/stick.img@@1M" ::amiga ::amiga/rom ::amiga/config
mcopy -i "$T/stick.img@@1M" "${ROM:-$B/initramfs-rom}" ::amiga/rom/test.rom
sed 's/^kickstart_rom_file=.*/kickstart_rom_file=test.rom/' "$ROOT/image/config/A4000.uae" > "$T/A4000.uae"
mcopy -i "$T/stick.img@@1M" "$T/A4000.uae" ::amiga/config

# two at a time: each one keeps two processors busy
one() {
    img="$2/stick.img"; [[ "$1" == plain ]] && img="$2/plain.img"
    timeout 170 python3 "$3/tools/h6_usb_qemu.py" "$3/work/build/Emu68-pih6-qemu.img" "$3/work/build/initramfs" "$4" "$1" "$img" > "$2/$1.txt" 2>&1
    rc=$?; cat "$2/$1.txt"; [[ $rc == 0 ]] || { echo "FAIL  $1 ($rc)"; exit 1; }
}
export -f one
rc=0
printf '%s\n' ${CASES:-ehci hub xhci plug plain} | xargs -P 2 -I{} bash -c 'one "$@"' _ {} "$T" "$ROOT" "$OUT" || rc=1
echo "Logs: $OUT"
[[ $rc == 0 ]] && echo PASSED || echo FAILED
exit $rc
