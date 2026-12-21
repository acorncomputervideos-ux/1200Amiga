#!/usr/bin/env bash
# Pi4000: the Compute Module 4's USB in QEMU, without a module (docs/CM4-BOARD.md).
#
#   scripts/test-cm4-usb-qemu.sh [folder for the logs]      default: work/out
#
# The driver alone: nothing on PCIe, a keyboard and a mouse behind a hub,
# pulled out and plugged in again; and with otg_mode=1 missing.
# Needs qemu-system-arm and gcc-aarch64-linux-gnu.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; OUT="${1:-$ROOT/work/out}"; mkdir -p "$OUT"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/inc" "$T/arm"
echo 'void kprintf(const char *f, ...);' > "$T/inc/support.h"
echo '#include <stddef.h>
void *memset(void *, int, size_t); void *memcpy(void *, const void *, size_t);
int memcmp(const void *, const void *, size_t); int strcmp(const char *, const char *); char *strchr(const char *, int);' > "$T/inc/string.h"
echo '#define AGA_FB_RESERVE 0
#define BM_XHCI_DMA_SIZE (2u << 20)' > "$T/inc/aga_glue.h"
touch "$T/inc/mmu.h" "$T/inc/A64.h"
cp "$ROOT/machine/Emu68/include/devicetree.h" "$T/inc/"
# "aga_glue.h" is looked for in the file's own folder first: work on copies
cp "$ROOT"/machine/arm/{bm_xhci.c,cm4_usb.c,cm4_usb.h,h6_usb.c,h6_usb.h,h6_usb_xhci.h,h6_hidpad.h,bm_mouse.h} "$T/arm/"
N="$ROOT/machine/Emu68/src/frf_usb/native"
build() {
    aarch64-linux-gnu-gcc -mbig-endian -O2 -Wall -Wno-unused-function -ffreestanding -fno-builtin -nostdlib -static -no-pie \
        -fno-pic -fno-stack-protector -mgeneral-regs-only -mstrict-align -mno-outline-atomics \
        -Wl,-EB,--build-id=none,-Ttext=0x40080000,--section-start=.start=0x40080000,-Ttext=0x40081000 \
        -I"$T/inc" -I"$N" "${@:2}" "$ROOT/tests/cm4_usb/test.c" "$T/arm/bm_xhci.c" "$T/arm/cm4_usb.c" "$N/frf_native_keyboard.c" -o "$T/$1.elf"
    aarch64-linux-gnu-objcopy -O binary "$T/$1.elf" "$T/$1.bin"
}
build on
build off '-DSTATUS="disabled"'
python3 "$ROOT/tools/cm4_usb_qemu.py" "$T/on.bin" "$T/off.bin" "$OUT"
