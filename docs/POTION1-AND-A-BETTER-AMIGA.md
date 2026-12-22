# Potion1 and the road to a better Amiga in the real case

*Assessment written 2026-12-22. Nothing here has been run on a real THEA1200.*
*It is a plan and an honest set of odds, not a finished recipe.*

## The short version

Three facts now sit next to each other:

1. **Your own project already builds the fast Amiga for this exact chip.**
   `work/build/cmake-build-pih6/Emu68.elf` is a bare-metal Emu68 kernel for the
   THEA1200's Allwinner H6. This is the "faster than a Pi 3" kind of Amiga from
   the Future Retro Fusion video. It exists; it has just never been booted on a
   real machine.

2. **The thing that was always missing is a way to *launch* it** on the locked
   console without opening the case. The port's plan (step 0) was the FEL
   USB-cable route: open the case, hold a button, send the kernel over USB.

3. **Potion1 gives a root shell on the console, entirely from a USB stick** — no
   case, no button, no serial. That is a brand-new door that didn't exist when
   the port's plan was written.

The question this document answers: **can Potion1's root shell be the launcher
the port needed?** Answer: maybe for the big prize, definitely for a smaller
but real win. Details below.

---

## Your three realistic options, honestly ranked

### Option A — Your own ROMs and games, no mod at all
*Risk: none. Effort: tiny. Already works today.*

The stock console already loads your own Kickstart ROMs and game disks from a
USB stick. If what you want is "my Amiga games, in the case", you do **not** need
Potion1 or anything in this document. Start here if you haven't.

What you don't get: anything faster or fuller than the built-in Amiberry-Lite.

### Option B — A fuller Amiberry as a native app, via Potion1
*Risk: low–medium (USB-only, firmware untouched). Effort: medium. Unproven but very plausible.*

Potion1 gives you a root shell on the console's own Linux. From there you can run
your own native ARM programs — including a **fuller build of Amiberry** than the
trimmed "Lite" one the console ships. That could add the things the Lite build
drops: RTG/Picasso96, more RAM, CD32, WHDLoad niceties, maybe networking.

- It runs as an ordinary Linux app on the console's existing, *working* drivers
  (HDMI, USB, the built-in keyboard). No bare-metal driver-writing needed.
- It stays on the USB stick and in RAM. The firmware is never written to.
- The hard parts: building an `armhf` Amiberry against this old glibc
  (≤ 2.34 for the payload; userland shows up to 2.38), wiring it to the Mali GPU
  blob that's already on the device, and feeding it the right config. Fiddly,
  but ordinary Linux porting work — no black magic.

This is the **sensible target**: a clearly better Amiga, in the real case, with
no board to build and nothing permanent done to the console.

### Option C — Your bare-metal Emu68 (the fast one), via Potion1
*Risk: the prize if it works; probably blocked; unproven. Effort: high.*

This is the dream: boot the `Emu68.elf` your project already builds, straight on
the console, from a USB stick, with no case-opening. The mechanism would be
**kexec** — a running Linux handing control to a different kernel.

Why it's uncertain, plainly:

- **kexec is probably not in this kernel.** The console runs a locked-down
  Allwinner BSP kernel (3.10.65). These almost never have kexec compiled in.
  Potion1's own recon didn't find it. If it's absent, this route is closed
  without opening the case. **This is the first thing to check** (see below).
- **Even with kexec, the hand-off differs.** Emu68's H6 start-up code expects to
  be entered the way U-Boot enters it (at "EL1", via `boota`, loaded at
  `0x4b000000`). A kexec entry doesn't match that out of the box, so the port
  would likely need adapting. Workable, but real engineering.

**The proven way to boot the bare-metal kernel is still the U-Boot route** —
`fatload usb 0:1 4b000000 pi4000.img; boota 4b000000`. Two honest points about
it:

- It is **non-destructive**: it only loads into RAM and runs. Power-cycle and
  you're back to the stock console, nothing written. So trying the fast Amiga
  this way can't brick anything.
- But reaching the U-Boot console needs the FEL/button or a serial adapter —
  i.e. opening the case, the thing you wanted to avoid.

So Option C splits in two:
- **C1 (clean, probably blocked):** Potion1 root shell → kexec → Emu68. No case.
  Depends entirely on kexec being present.
- **C2 (proven, needs the case):** U-Boot → `boota` → Emu68. Reversible, but
  hands-on with the hardware.

---

## What has to be checked on the real device

None of this can be settled from here. On your console, in order:

1. **Firmware version.** Options → System information. Potion1 is confirmed on
   **1.0.0 and 1.0.3**, *not yet* on 1.0.5. If you're on 1.0.5, Potion1 itself
   may not work yet, and everything above waits on that.
2. **Does Potion1 come up at all** on your firmware (root shell reached).
3. **Is kexec available?** From the root shell: `zcat /proc/config.gz | grep -i
   kexec` (or look for a `kexec` binary / `/sys/kernel/kexec_loaded`). This one
   check decides whether Option C1 is even possible.

I can turn each of these into an exact, copy-paste set of commands once you know
your firmware version.

---

## The safe way to try Potion1 (USB only)

This is the route that **cannot brick the console** — it leaves the firmware
alone and runs from a USB stick.

1. **Check firmware first** (above). Make sure it's 1.0.0 or 1.0.3.
2. Format a USB stick and add the Potion1 disk image to the carousel the same
   way you'd add any other game (its `.hdf` + `.cfg`).
3. Launch it. On first boot it tells you on-screen to press **F9 → Paths**, set
   the "Plugins path" to `/tmp`, then press Enter — and you drop into a root
   shell.
4. **Do not run the `softmod.sh` / "make permanent" step.** That is the only
   part that writes to the console's internal flash and the only part that can
   brick it if power is lost mid-write. You never need it — the F9 flow works
   every boot.

That's it: a root shell, firmware untouched, reversible by pulling the stick.

---

## Risk summary

| Path | Writes to console? | Can it brick? | Reversible | Proven |
|---|---|---|---|---|
| A: own ROMs/games | no | no | yes | yes |
| B: fuller Amiberry (native app) | no (USB only) | no | yes | not yet |
| C1: bare-metal via kexec | no (USB only) | no | yes | unknown (needs kexec) |
| C2: bare-metal via U-Boot | no (RAM load) | no* | yes | route proven, kernel untested |
| Potion1 "make permanent" step | **yes (NAND)** | **yes if power lost** | yes | — avoid |

\* C2's *boot* is RAM-only and safe; the risk there is opening the case, not the software.

---

## My recommendation

- **If you just want your Amiga in the case:** Option A. Done this weekend, no risk.
- **If you want a genuinely better Amiga with no board and nothing permanent:**
  Option B is the sweet spot. Potion1 (USB, F9 flow) → a fuller Amiberry.
- **Option C (the fast bare-metal one) is the enthusiast prize.** It's worth
  finding out if C1 is open, because if kexec is there, you'd get the
  faster-than-a-Pi-3 Amiga on the real console from a USB stick — the best
  possible outcome. One command on the device tells us. If kexec is absent, C2
  still works but means opening the case.

**Next concrete step:** tell me your firmware version. If it's 1.0.0 or 1.0.3,
I'll write you the exact Potion1 setup steps and the three device checks as
copy-paste commands, and we'll know within minutes which doors are open.
