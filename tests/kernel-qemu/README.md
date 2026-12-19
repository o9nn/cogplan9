# Building and booting the cognitive kernel

`build-and-boot.sh` builds a Plan 9 pc kernel from this tree with the real
Plan 9 toolchain, on Linux, and boots it in QEMU far enough to start the
cognitive subsystem. It uses the test configuration `sys/src/9/pc/pccog`:
the core devices, the `cog` device and objects, a serial port, and only
the boot program in its bootdir.

    SELFTEST=1 tests/kernel-qemu/build-and-boot.sh

It passes when the kernel prints `cognitive kernel initialized`. With
`SELFTEST=1` the test build also runs the kernel's cognitive unit tests
(`sys/src/9/port/cogtest.c`) at boot, and they must all pass. The boot
then stops at `root is from`, since the test image has no root file system.

## What it needs

- A Linux host (tested on WSL2 Ubuntu) with gcc and 32-bit support
  (`gcc-multilib`, `libc6-dev-i386`), git, python3 and `qemu-system-i386`.
- plan9port, for `mk`, `rc`, `sed`, `xd` and `9c` (`PLAN9`, default
  `~/plan9port`).
- An Inferno source tree, whose `utils/` hold the Plan 9 compilers `8c`,
  `8a` and `8l` (`INFERNO`, default `../cogfernos` beside this tree).

Everything is built under `WORK` (default `~/p9build`); nothing outside it
changes. No root, mounts or chroot: the tree is copied there and its
absolute Plan 9 paths are rewritten to point into the copy.

## Steps

1. Builds Inferno's `mk`, then `8c`, `8a`, `8l`, `iar` (Plan 9 `ar`) and
   `data2s` as 32-bit Linux programs.
2. Copies the parts of this tree the kernel needs. `sys/src/9/boot/aux.c`
   and `sys/src/cmd/aux/` come from git, because Windows cannot hold a
   file or directory named `aux`.
3. Builds the libraries the kernel and boot program link: libc, libip,
   libsec, libmp, libdraw, libmemdraw, libmemlayer, libauth, libauthsrv
   and libbio.
4. Builds `9pccog` with the kernel's own mkfile.
5. Pads the image so its data sits on the page the kernel expects (8l
   packs it straight after the text in the file), boots it with
   `qemu-system-i386 -kernel`, and reads the console from video memory.

## Host-only adjustments

These are made to the copy under `WORK`, not to this tree:

- `MKSHELL=rc` at the top of each mkfile, because plan9port's `mk` takes
  the recipe shell from mkfiles only.
- `libmach`'s `fsub` renamed, because it clashes with a newer glibc.
- `aux/mklatinkbd` is built for Linux with plan9port, without fortify.
- The checked-in `systab.h` is used rather than regenerated, because
  `mksystab`'s `sam` step misbehaves under plan9port.
