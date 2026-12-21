#!/usr/bin/env bash
# Pi4000: the THEA1200 kernel in QEMU, without a THEA1200 (docs/THEA1200.md).
#
#   scripts/test-thea1200-qemu.sh [folder]         default: work/out/thea1200-qemu
#   ROM=kick31.rom scripts/test-thea1200-qemu.sh   with your own Kickstart
#
# QEMU has no THEA1200. This runs a variant of the kernel (H6_QEMU) on its
# "virt" machine: same processor, same memory addresses, but another serial
# port and picture output. Needs qemu-system-arm, dtc, mtools, parted.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; B="$ROOT/work/build"
OUT="${1:-$ROOT/work/out/thea1200-qemu}"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
echo "Building the QEMU variant of the kernel ..."
PI=h6-qemu bash "$ROOT/scripts/build-kernel.sh" > "$T/log" 2>&1 || { tail -30 "$T/log" >&2; exit 1; }
READY=()
if [[ -n "${ROM:-}" ]]; then
    mkdir -p "$T/c/amiga/rom" "$T/c/amiga/config"
    cp "$ROM" "$T/c/amiga/rom/test.rom"
    sed 's/^kickstart_rom_file=.*/kickstart_rom_file=test.rom/' "$ROOT/image/config/A4000.uae" > "$T/c/amiga/config/A4000.uae"
    export CONTENT="$T/c"
    READY=("Kickstart hat")                 # Kickstart 2.04 and later; 1.3 never says so
fi
ONLY_DISK=1 bash "$ROOT/scripts/make-thea1200.sh" "$T"
echo "Running for up to two minutes. No window opens."
rc=0
python3 "$ROOT/tools/h6_qemu.py" "$B/Emu68-pih6-qemu.img" "$B/initramfs" "$T/disk.img" "$OUT" 100 "${READY[@]}" || rc=$?
echo "Pictures and log: $OUT"
echo "Not tested here: the THEA1200's own display, its U-Boot and its firmware."
exit $rc
