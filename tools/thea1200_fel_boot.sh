#!/bin/sh
# thea1200_fel_boot.sh - load and run the bare-metal Emu68 kernel on THE A1200
# over the USB cable, using the H6's FEL (BROM USB) mode.
#
# This is the *proven-route* loader for Option C2 (see
# docs/POTION1-AND-A-BETTER-AMIGA.md). It loads nothing permanently: a
# power-cycle returns the console to the stock firmware. The one hands-on part
# is entering FEL mode, which needs the internal uBOOT button (case open) -
# see docs/THEA1200-USB-CABLE.md. There is no button-free bootloader route.
#
# !!! UNTESTED ON REAL HARDWARE as of 2026-12-22. Verify each step. !!!
#
# REQUIRES
#   - sunxi-tools (provides `sunxi-fel`), ideally with arm64-FEL support
#     (the 2020 "sunxi: Add arm64 FEL support" work; older builds cannot
#     properly return into FEL from an AArch64 SPL).
#   - An H6 U-Boot SPL to initialise DRAM: u-boot-sunxi-with-spl.bin built from
#     an H6 config (e.g. orangepi_one_plus_defconfig). FEL has no built-in DRAM
#     init for the H6, so DRAM must be set up by the SPL first.
#   - The raw kernel image Emu68-h6.img:
#        aarch64-linux-gnu-objcopy -O binary Emu68.elf Emu68-h6.img
#     (first 4 bytes are a branch; bytes 56..59 are "ARM\x64").
#
# USAGE
#   SPL=u-boot-sunxi-with-spl.bin IMG=Emu68-h6.img ./thea1200_fel_boot.sh
#
# The default load address is 0x40080000 - the KERNEL address the vendor image,
# tools/h6_bootimg.py and machine/arm/h6.h all use (U-Boot's `boota` copies the
# kernel there before jumping). We load the raw kernel straight to it and warm-
# reset into AArch64, skipping the Android boot-image wrapper.
#
# SPDX-License-Identifier: MIT
set -e

SPL=${SPL:?set SPL=path to an H6 u-boot-sunxi-with-spl.bin (for DRAM init)}
IMG=${IMG:-Emu68-h6.img}
ADDR=${ADDR:-0x40080000}

[ -f "$SPL" ] || { echo "no SPL at $SPL"; exit 1; }
[ -f "$IMG" ] || { echo "no kernel at $IMG"; exit 1; }

# sanity: the kernel must be a raw arm64 Image (magic "ARM\x64" at offset 56)
magic=$(dd if="$IMG" bs=1 skip=56 count=4 2>/dev/null | od -An -c | tr -d ' \n')
case "$magic" in
  *ARM*) : ;;  # od renders the 0x64 byte variably; the "ARM" is the tell
  *) echo "WARNING: $IMG does not look like a raw arm64 Image (no ARM\\x64 magic)";;
esac

echo "[*] waiting for an H6 in FEL mode (hold the uBOOT button at power-on)..."
sunxi-fel ver

echo "[*] initialising DRAM via the U-Boot SPL"
# `spl` loads and runs the SPL (which sets DRAM up) and returns to FEL.
sunxi-fel spl "$SPL"

echo "[*] writing kernel $IMG -> $ADDR"
sunxi-fel -p write "$ADDR" "$IMG"

echo "[*] warm-reset into AArch64 at $ADDR"
# reset64 issues an RMR AArch64 warm boot at the address. Emu68's start code
# (machine/arm/h6_start.h) is written to cope with entry at EL1 or EL2, MMU and
# caches off - which is the state a warm reset leaves.
sunxi-fel reset64 "$ADDR"

echo "[OK] handed off to Emu68. Watch the console's HDMI output."
echo "     Nothing was written to flash; power-cycle to return to stock."
