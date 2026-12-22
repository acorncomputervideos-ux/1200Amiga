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

**Honest correction (see research findings below):** "fuller Amiberry" is *not*
simply "better" on this chip. On ARM, the ARM **JIT lives in Amiberry-*Lite***,
not in full Amiberry — so a full build would gain features (RTG, newer core) but
*lose* the JIT and likely run slower. The real Option-B win is a *newer or less
trimmed Amiberry-Lite*, or a native app using the proven Team Pandory runtime —
not a jump to full Amiberry. The big speed leap is still Option C.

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

## Research findings (2026-12-22)

Work done from the dev container, no console needed, across the four threads:

**A — Option B reality check + a ready-made precedent.**
- On ARM the JIT is in Amiberry-**Lite**, so swapping to full Amiberry would
  *cost* speed. Option B therefore means a newer/less-trimmed *Lite*, not full
  Amiberry.
- **Team Pandory already did the hard part on the sister console.** Their
  Pandory500 mod runs native, hardware-accelerated apps (DarkPlaces Quake at
  720p/60) on THE A500 mini via the *same* "hidden Amiberry native-code" trick
  Potion1 uses — from USB, device unmodified. Crucially, **the A500 mini is also
  an Allwinner H6**, so their open-sourced GCC-12 toolchain and their Mali/UDEV
  native runtime are a direct template (and possibly reusable binaries) for a
  native app on THE A1200. Code: code.teampandory.com.
- Confirmed in-container: a native `armhf` payload builds cleanly and caps at
  **GLIBC_2.34**, which the device (userland up to 2.38) will load. So building
  our own native H6 code here is proven to work.

**B — one-tap launcher.** Potion1 drops you at a shell; a small launcher turns
that into "boot straight into the better Amiga". The practical form is a
`launch.sh` the shell runs (remount the stick exec / copy the binary to `/tmp`,
set env, exec the target); the fully hands-free form is a payload variant that
execs the launcher instead of `/bin/sh`. Deferred until Option B actually has a
binary to launch — no point auto-starting nothing.

**C — the bare-metal FEL loader now exists.** `tools/thea1200_fel_boot.sh`
(untested on hardware) loads the raw `Emu68-h6.img` to `0x40080000` — the KERNEL
address `tools/h6_bootimg.py` and `machine/arm/h6.h` use — after an H6 U-Boot
SPL inits DRAM, then `sunxi-fel reset64` warm-boots into it in AArch64. `sunxi-fel`
has exactly the needed verbs (`spl`/`write`/`reset64`). The kernel image I built
from `Emu68.elf` is a valid arm64 Image (branch + `ARM\x64` magic). Caveats:
needs arm64-FEL-capable sunxi-tools and an H6 SPL, and still needs the internal
button to *enter* FEL — it just makes the load push-button once you're there.

**D — is there a button-free bootloader route? No.** `efex` is just FEL (needs
the button); `fastboot` needs U-Boot's prompt, which needs serial or the button
to reach. The console's boot log confirms `bootcmd=run setargs_nand boot_normal`
— it boots the stock kernel from NAND and never checks USB. So the only
button-free paths onto the machine are **Potion1** (into Linux) and, if the
kernel has it, **kexec** (into bare-metal). D confirms the map rather than opening
a new door.

### Deeper dig — is there ANY button-free bare-metal route?

Chased two more ideas to the ground:

- **A custom kernel module that jumps to bare-metal** (a hand-rolled kexec).
  Module loading *is* open on the device (`rcS` plainly `insmod`s the Mali
  driver, no signature wall), which was the encouraging part. But the jump
  itself needs arm64's `cpu_soft_restart` (identity-mapped, MMU-off reset
  primitive) — the *same* ~2016-era machinery kexec needs, which a 2013-era
  3.10 kernel most likely lacks. So this doesn't dodge the core problem; it just
  adds the burden of an exact-match kernel build. **If the recon shows no kexec,
  assume no soft-restart either.** The recon's `kexec` line remains the single
  decider for button-free bare-metal.
- **Editing U-Boot's `bootcmd` to boot from USB** — would need writing the boot
  environment in NAND (brick-risk, and we avoid NAND writes). Not pursued.

**Conclusion:** button-free bare-metal lives or dies on that one `kexec` check,
and the honest expectation is "not present." Everything else bare-metal needs the
case open (FEL, via `tools/thea1200_fel_boot.sh`).

### The Option-B ceiling is higher than "a better Amiberry" — see Pandory

The sister console, **THE A500 mini, is the same Allwinner H6**, and
**[Team Pandory](https://github.com/TeamPandory/pandory500)** has already built,
on that chip, exactly the kind of thing Option B is reaching for:

- A full **native RetroArch with OpenGL** (so the Mali GPU is driven), from a
  **FAT32 USB stick**, device unmodified — including an **Amiga core (PUAE)**
  with ADF/IPF, plus ScummVM, DOSBox, PPSSPP, Quake/Doom, C64, SNES, PS1 and
  more. Native input via Linux UDEV (bypassing SDL2).
- Same entry trick as Potion1 (abusing Amiberry's native-code hook; their
  bootstrap `host-rum` is the A500 equivalent of Potion1's payload).
- Their toolchain and most code are **open (GPL)** at code.teampandory.com — a
  real head start for building native H6 binaries.

**What this means for THE A1200, honestly:** every hard piece (GL on Mali,
native RetroArch, UDEV input, USB loading) is *proven on this exact silicon*. But
Pandory's binaries are built for the A500 mini's firmware; the A1200 has
different firmware (`manhattan`), a different Amiberry build, and `host-rum` is
closed/A500-specific. So the A1200 route is: **Potion1 as the (open) doorway →
rebuild a Pandory-style native runtime → run RetroArch/PUAE & friends.** That's a
real project, not a copy-paste — but it upgrades Option B's realistic ceiling
from "a nicer Amiberry" to "a full GL-accelerated multi-system box, Amiga
included, from a stick."

### OverBerry — someone's already built the "full 64-bit Amiberry in the case"

Found in the wild (Dec 2026, EAB / GenerationAmiga / Oasis BBS): **OverBerry**, a
custom firmware that **replaces THE A1200's entire software stack** with a **full
64-bit Amiberry** (not the stock 32-bit Lite derivative), boots directly from
internal storage (no USB stick needed to start), and adds per-game hardware
settings, rewind, a shared box-art view and Wi-Fi via a USB dongle.

This is close to the dream — a genuinely better Amiga, running as the console
itself, in the case. **But the catch is exactly the route ruled out at the
start: the developer installs it from a PC over a USB cable — i.e. the FEL
route** (internal uBOOT button + PC + cable). There is no USB-stick install.

Caveats, honestly: as of late Dec 2026 it's **unreleased and in development**,
the GitHub repo is **disputed/unverified** (two different accounts were linked;
a moderator asked "which GitHub?"), the community flagged it as new and possibly
machine-generated, and a full-firmware flash carries real brick risk. **Not
something to put on your console yet** — one to watch on the
[EAB "Hacks, Mods, Downloads for THE A1200" thread](https://eab.abime.net/showthread.php?p=1839724).

**What it proves for us:** custom firmware (and by extension bare-metal) on THE
A1200 is real and achievable, and the community's actual install route is **FEL
over the USB cable** — the very thing `tools/thea1200_fel_boot.sh` tools up. So
if the one-time FEL route (case open once, button, PC cable — no soldering, no
permanent serial) is ever acceptable, *both* OverBerry's full Amiberry *and* our
bare-metal Emu68 become reachable by the same path. If it is not, Potion1
(USB-only) remains the no-case route, with the Option-B ceiling above.

### Option A is well-documented too

The dump's `usb-provisioning.md` shows the stock launcher looks on USB for your
own **system/work VHD/HDF and system UAE** — i.e. a full custom Workbench 3.1 +
games, no mod. The factory Workbench files are even extractable from the device's
`/usr/share/manhattan/resources.bod` (a SquashFS), so you can start from the
stock environment and customise it. (Offsets are per-firmware; the dump's are for
1.0.3, so on 1.0.0 they'd be found, not hard-coded.)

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
