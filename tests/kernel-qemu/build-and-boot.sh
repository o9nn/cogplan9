#!/bin/bash
#
# Build the pccog kernel with the real Plan 9 toolchain on Linux and boot it
# in QEMU, as far as the cognitive subsystem: the kernel must print
# "cognitive kernel initialized", and with SELFTEST=1 it also runs the
# kernel's cognitive unit tests (port/cogtest.c) at boot, which must pass.
#
# Needs, on a Linux host (tested on WSL2 Ubuntu):
#   gcc with 32-bit support (gcc-multilib, libc6-dev-i386), git, python3,
#   qemu-system-i386, plan9port (for mk, rc, sed, xd, 9c), and an Inferno
#   source tree, whose utils/ have the Plan 9 compilers 8c, 8a and 8l.
#
# Nothing outside $WORK is changed: the Plan 9 tree is copied there and
# its absolute paths (/sys, /386, /lib, /$objtype) are rewritten to point
# into the copy, so no root, mounts or chroot are needed.
#
# usage: SELFTEST=1 tests/kernel-qemu/build-and-boot.sh
#
# Copyright (C) 2026 by OpenCog Foundation
# SPDX-License-Identifier: AGPL-3.0-or-later

set -u
REPO=${REPO:-$(cd "$(dirname "$0")/../.." && pwd)}	# this cogplan9 tree
INFERNO=${INFERNO:-$REPO/../cogfernos}			# an Inferno tree with utils/
PLAN9=${PLAN9:-$HOME/plan9port}
export PLAN9
WORK=${WORK:-$HOME/p9build}
SELFTEST=${SELFTEST:-}
WAIT=${WAIT:-12}		# seconds to let the kernel run before reading its screen

INF=$WORK/inferno
D=$WORK/root
LOG=$WORK/logs
SED=/usr/bin/sed
mkdir -p $LOG

die() { echo "build-and-boot: $*" >&2; exit 1; }
step() { echo "== $*"; }

# Files whose names Windows cannot hold (aux) are missing from a checkout
# made there; take them from git.
fromgit() {
	git -c safe.directory='*' -C $REPO show HEAD:$1 | tr -d '\r'
}

toolchain() {
	step "Plan 9 compilers from $INFERNO/utils"
	[ -x $INF/Linux/386/bin/8l ] && [ -x $INF/Linux/386/bin/iar ] && return
	rm -rf $INF; mkdir -p $INF/Linux/386
	(cd $INFERNO && cp -r mkconfig mkfiles makemk.sh include lib9 libbio utils $INF/)
	cp -r $INFERNO/Linux/386/include $INF/Linux/386/
	find $INF -type f \( -name '*.[chylsS]' -o -name 'mk*' -o -name '*.sh' \) -exec $SED -i 's/\r$//' {} +
	$SED -i "s#^ROOT=.*#ROOT=$INF#" $INF/mkconfig
	# libmach's fsub clashes with glibc's newer fsub()
	$SED -i 's/\bfsub\b/machfsub/g' $INF/utils/libmach/*.c
	mkdir -p $INF/Linux/386/bin $INF/Linux/386/lib
	(cd $INF && sh makemk.sh > $LOG/makemk.log 2>&1) || die "makemk failed: see $LOG/makemk.log"
	# makemk built its libraries 64-bit to make mk; the rest is 32-bit
	rm -f $INF/Linux/386/lib/*.a
	find $INF -name '*.o' -delete
	for d in lib9 libbio utils/iyacc utils/cc utils/8a utils/8c utils/8l utils/libmach utils/iar utils/data2s; do
		(cd $INF/$d && PATH=$INF/Linux/386/bin:$PATH mk install > $LOG/mk.$(basename $d).log 2>&1) ||
			die "building $d failed: see $LOG/mk.$(basename $d).log"
	done
}

tree() {
	step "Plan 9 tree in $D"
	rm -rf $D; mkdir -p $D/386/lib $D/386/bin $D/sys/src/cmd $D/lib $D/p9bin/aux
	cp -r $REPO/386/mkfile $REPO/386/include $D/386/
	cp -r $REPO/sys/include $D/sys/
	cp $REPO/sys/src/mkfile.proto $D/sys/src/
	for f in mksyslib mkone mkmany mklib; do cp $REPO/sys/src/cmd/$f $D/sys/src/cmd/; done
	for d in libc libip libsec libmp libdraw libmemdraw libmemlayer libauth libauthsrv libbio libmach boot 9; do
		cp -r $REPO/sys/src/$d $D/sys/src/
	done
	tr -d '\r' < $REPO/lib/keyboard > $D/lib/keyboard
	find $D -type f -exec $SED -i 's/\r$//' {} +
	fromgit sys/src/9/boot/aux.c > $D/sys/src/9/boot/aux.c
	# plan9port's mk takes the recipe shell from each mkfile, not from the environment
	for f in $(find $D -type f \( -name mkfile -o -name 'mkfile.*' -o -name mksyslib -o -name mkone \
			-o -name mkmany -o -name mklib -o -name portmkfile -o -name bootmkfile \)); do
		head -1 $f | grep -q '^#!' || $SED -i '1i MKSHELL=rc' $f
	done
	# absolute Plan 9 paths into the copy
	find $D/sys $D/386 -type f \( -name 'mk*' -o -name '*mkfile*' -o -name '*.[chs]' -o -name 'pc*' \) \
		-exec $SED -i -E \
		-e "s#(^|[[:space:]<\"=({:])/(sys|386|lib)/#\1$D/\2/#g" \
		-e "s#(^|[[:space:]<\"=({:])/\\\$objtype/#\1$D/\$objtype/#g" {} +
	for f in $D/sys/src/9/port/mk* $D/sys/src/9/boot/mkboot; do
		head -1 $f | grep -q '^#!/bin/rc' && $SED -i "1s|^#!/bin/rc|#!$PLAN9/bin/rc|" $f
	done
	# mksystab's sam step misbehaves under plan9port: use the checked-in systab.h
	tr -d '\r' < $REPO/sys/src/9/port/systab.h | $SED "s#\"/sys/#\"$D/sys/#" > $D/sys/src/9/port/systab.h
	# newer than sys.h and mksystab, which were just edited in the same second
	touch -d "+1 hour" $D/sys/src/9/port/systab.h
}

hosttools() {
	step "host tools"
	for b in 8c 8a 8l data2s; do cp $INF/Linux/386/bin/$b $D/p9bin/; done
	cp $INF/Linux/386/bin/iar $D/p9bin/ar
	cp $INF/Linux/386/bin/data2s $D/p9bin/aux/data2s
	printf '#!/bin/bash\nread e; e=${e%%%%=*}; printf "0x%%x\\n" $((e))\n' > $D/p9bin/dbcalc
	printf '#!/bin/bash\nfor f; do echo "$f: $(stat -c %%s "$f") bytes"; done\n' > $D/p9bin/size
	{ echo "#!$PLAN9/bin/rc"; tr -d '\r' < $REPO/rc/bin/membername | tail -n +2; } > $D/p9bin/membername
	chmod +x $D/p9bin/dbcalc $D/p9bin/size $D/p9bin/membername
	t=$(mktemp -d)
	fromgit sys/src/cmd/aux/mklatinkbd.c > $t/mklatinkbd.c
	(cd $t && PATH=$PLAN9/bin:$PATH 9c -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 mklatinkbd.c &&
		PATH=$PLAN9/bin:$PATH 9l -o $D/p9bin/aux/mklatinkbd mklatinkbd.o) > $LOG/mklatinkbd.log 2>&1 ||
		die "mklatinkbd failed: see $LOG/mklatinkbd.log"
	rm -rf $t
}

p9env() {
	export objtype=386 cputype=386 ccroot=$D MKSHELL=rc PLAN9
	export INCLUDE="$D/386/include $D/sys/include"
	export PATH=$D/p9bin:$PLAN9/bin:/usr/bin:/bin
}

libs() {
	step "libraries"
	(p9env
	for l in libc libip libsec libmp libdraw libmemdraw libmemlayer libauth libauthsrv libbio; do
		(cd $D/sys/src/$l && mk install > $LOG/lib.$l.log 2>&1) || die "$l failed: see $LOG/lib.$l.log"
	done) || exit 1
}

kernel() {
	step "kernel 9pccog"
	cd $D/sys/src/9/pc
	if [ -n "$SELFTEST" ]; then
		# test build only: run the cognitive unit tests at boot
		$SED -i 's|^\(\s*\)print("cognitive kernel initialized\\n");|&\n\1runcognitvetests();|' main.c
		$SED -i 's|^\tuarti8250$|&\n\tcogtest|' pccog
	fi
	(p9env; mk CONF=pccog 9pccog > $LOG/kernel.log 2>&1) || die "kernel failed: see $LOG/kernel.log"
	[ -f 9pccog ] || die "no kernel: see $LOG/kernel.log"
}

# 8l puts the data on the next page in memory but straight after the text
# in the file; a multiboot loader copies the file as it is, so pad it.
pad() {
	python3 - $D/sys/src/9/pc/9pccog $WORK/9pccog.mb <<'PY'
import struct, sys
b = open(sys.argv[1], 'rb').read()
magic, text, data = struct.unpack('>3I', b[:12])
etext = 0xf0100020 + text
pad = ((etext + 4095) & ~4095) - etext
open(sys.argv[2], 'wb').write(b[:32] + b[32:32+text] + b'\0' * pad + b[32+text:32+text+data])
PY
}

boot() {
	step "boot in QEMU"
	pad
	rm -f $LOG/screen.bin
	( sleep $WAIT; echo "pmemsave 0xb8000 4000 \"$LOG/screen.bin\""; sleep 1; echo quit ) |
		timeout $((WAIT + 30)) qemu-system-i386 -kernel $WORK/9pccog.mb -m 256 -display none \
			-monitor stdio > $LOG/qemu.log 2>&1
	[ -f $LOG/screen.bin ] || die "no screen dump: see $LOG/qemu.log"
	python3 - $LOG/screen.bin > $LOG/screen.txt <<'PY'
import sys
b = open(sys.argv[1], 'rb').read()
t = bytes(b[i] for i in range(0, len(b), 2)).decode('latin-1')
for r in range(25):
    line = t[r*80:(r+1)*80].rstrip()
    if line:
        print(line)
PY
	cat $LOG/screen.txt
	grep -q 'cognitive kernel initialized' $LOG/screen.txt || die "the cognitive subsystem did not start"
	if [ -n "$SELFTEST" ]; then
		grep -q 'All tests PASSED' $LOG/screen.txt || die "the cognitive self-test did not pass"
	fi
	echo "build-and-boot: ok"
}

[ -d $INFERNO/utils/8c ] || die "no Inferno tree with utils/8c at $INFERNO"
[ -x $PLAN9/bin/mk ] || die "no plan9port at $PLAN9"
command -v qemu-system-i386 > /dev/null || die "qemu-system-i386 is not installed"
toolchain
tree
hosttools
libs
kernel
boot
