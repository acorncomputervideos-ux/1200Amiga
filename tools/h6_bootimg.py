#!/usr/bin/env python3
"""Packs kernel and initramfs as an Android boot image, version 0 - what the
THEA1200's U-Boot starts with "boota" (docs/THEA1200.md).

  h6_bootimg.py kernel initramfs output

The load addresses are the ones the vendor's own image uses; machine/arm/h6.h
and image/thea1200/thea1200.dts rely on them.

SPDX-License-Identifier: MIT
"""
import hashlib, struct, sys

KERNEL, RAMDISK, SECOND, TAGS, PAGE = 0x40080000, 0x41000000, 0x40f00000, 0x40000100, 2048

def main():
    kernel, ramdisk = (open(f, "rb").read() for f in sys.argv[1:3])
    if kernel[56:60] != b"ARM\x64":
        sys.exit("ERROR: %s is not an arm64 kernel image" % sys.argv[1])
    if KERNEL + len(kernel) > RAMDISK:
        sys.exit("ERROR: the kernel is too large")
    sha = hashlib.sha1()
    for part in (kernel, ramdisk, b""):
        sha.update(part); sha.update(struct.pack("<I", len(part)))
    head = struct.pack("<8s10I16s512s32s1024s", b"ANDROID!", len(kernel), KERNEL, len(ramdisk), RAMDISK,
                       0, SECOND, TAGS, PAGE, 0, 0, b"pi4000", b"", sha.digest(), b"")
    pad = lambda b: b + bytes(-len(b) % PAGE)
    with open(sys.argv[3], "wb") as f:
        f.write(pad(head) + pad(kernel) + pad(ramdisk))
    print("Written: %s (kernel %d KB, initramfs %d KB)" % (sys.argv[3], len(kernel) >> 10, len(ramdisk) >> 10))

main()
