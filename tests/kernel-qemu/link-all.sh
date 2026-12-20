#!/bin/bash
#
# Build every kernel configuration in sys/src/9 for its architecture
# (386, arm, power, mips) with the real Plan 9 compilers, to show that each
# links with the cognitive objects.  Run build-and-boot.sh first: this
# script reuses its toolchain and tree under $WORK.
#
# Each configuration is built as it is, except that its bootdir is cut to
# the boot program: the other bootdir entries are Plan 9 user programs,
# which this host does not build.
#
# usage: tests/kernel-qemu/link-all.sh [arch ...]
#
# Copyright (C) 2026 by OpenCog Foundation
# SPDX-License-Identifier: AGPL-3.0-or-later

set -u
REPO=${REPO:-$(cd "$(dirname "$0")/../.." && pwd)}
PLAN9=${PLAN9:-$HOME/plan9port}
WORK=${WORK:-$HOME/p9build}
export PLAN9
INF=$WORK/inferno
D=$WORK/root
LOG=$WORK/logs
SED=/usr/bin/sed
GREP=/usr/bin/grep
TR=/usr/bin/tr
TOUCH=/usr/bin/touch
[ -x $INF/Linux/386/bin/8l ] && [ -d $D/sys/src/9 ] || { echo "link-all: run build-and-boot.sh first" >&2; exit 1; }

fromgit() {
	git -c safe.directory='*' -C $REPO show HEAD:$1 | $TR -d '\r'
}

# objtype, compiler letter, configurations
ARCHS='
386	8	pc/pc pc/pcauth pc/pccd pc/pccpu pc/pccpuf pc/pcdisk pc/pcf pc/pcflop pc/pcfs pc/pccog
arm	5	bcm/pi bcm/picpu bcm/pifat kw/plug kw/plugnv omap/beagle teg2/ts
power	q	mtx/mtx mtx/mtxcpu ppc/ucu ppc/blast
mips	v	rb/rb
'

prepare() {
	# kernel files the build-and-boot rewrite does not name, such as mtx/initcode
	$GREP -rlIE '(^|[[:space:]<"=({:])/(sys|386|lib|arm|power|mips|\$objtype)/' $D/sys/src/9 | while read f; do
		$SED -i -E -e "s#(^|[[:space:]<\"=({:])/(sys|386|lib|arm|power|mips)/#\1$D/\2/#g" \
			-e "s#(^|[[:space:]<\"=({:])/\\\$objtype/#\1$D/\$objtype/#g" "$f"
	done
	# Plan 9 strip, /fd/1 as /dev/stdout, and -lc spelled out (vl makes it /mips/lib/libc.a)
	[ -x $INF/Linux/386/bin/kstrip ] ||
		(cd $INF/utils/kstrip && PATH=$INF/Linux/386/bin:/usr/bin:/bin mk install > $LOG/mk.kstrip.log 2>&1)
	cp $INF/Linux/386/bin/kstrip $D/p9bin/strip
	$SED -i 's#/fd/1#/dev/stdout#g' $D/sys/src/9/*/mkfile
	$SED -i -E "s# -lc( |$)# $D/\\\$objtype/lib/libc.a\\1#" $D/sys/src/9/*/mkfile
	# headers under sys/src/cmd/aux, which a Windows checkout cannot hold
	mkdir -p $D/sys/src/cmd/aux/vga
	for h in pci.h radeon.h riva_tbl.h vga.h; do
		fromgit sys/src/cmd/aux/vga/$h > $D/sys/src/cmd/aux/vga/$h
	done
	# generated .i files: keep the checked-in ones (their generator, aux/na, is under aux too)
	for f in $REPO/sys/src/9/*/*.i; do
		d=$(basename $(dirname $f))
		$TR -d '\r' < $f > $D/sys/src/9/$d/$(basename $f)
		$TOUCH -d "+1 hour" $D/sys/src/9/$d/$(basename $f)
	done
	# the pc tree as checked in, not as a SELFTEST run left it
	for f in main.c pccog; do
		$TR -d '\r' < $REPO/sys/src/9/pc/$f |
			$SED -E "s#(^|[[:space:]<\"=({:])/(sys|386|lib)/#\1$D/\2/#g" > $D/sys/src/9/pc/$f
	done
}

arch() {
	O=$1; C=$2; shift 2
	echo "== $O"
	for t in a c l; do
		(cd $INF/utils/$C$t && PATH=$INF/Linux/386/bin:/usr/bin:/bin mk install > $LOG/mk.$C$t.log 2>&1) ||
			{ echo "FAIL ${C}$t: see $LOG/mk.$C$t.log"; return 1; }
		cp $INF/Linux/386/bin/$C$t $D/p9bin/
	done
	if [ $O != 386 ]; then
		rm -rf $D/$O; mkdir -p $D/$O/lib $D/$O/bin
		cp -r $REPO/$O/mkfile $REPO/$O/include $D/$O/
		find $D/$O -type f -exec $SED -i 's/\r$//' {} +
		$SED -i '1i MKSHELL=rc' $D/$O/mkfile
		find $D/$O -type f -exec $SED -i -E \
			-e "s#(^|[[:space:]<\"=({:])/(sys|386|lib|$O)/#\1$D/\2/#g" \
			-e "s#(^|[[:space:]<\"=({:])/\\\$objtype/#\1$D/\$objtype/#g" {} +
	fi
	(
	export objtype=$O cputype=386 ccroot=$D MKSHELL=rc
	export INCLUDE="$D/$O/include $D/sys/include"
	export PATH=$D/p9bin:$PLAN9/bin:/usr/bin:/bin
	for l in libc libip libsec libmp libdraw libmemdraw libmemlayer libauth libauthsrv libbio; do
		(cd $D/sys/src/$l && mk install > $LOG/$O.$l.log 2>&1) ||
			{ echo "FAIL $O $l: see $LOG/$O.$l.log"; exit 1; }
	done
	for dc; do
		d=${dc%/*}; c=${dc#*/}
		cd $D/sys/src/9/$d
		awk '/^bootdir/{print; print "\tboot$CONF.out boot"; skip=1; next}
			skip && /^(\t|#)/{next} {skip=0; print}' $c > $c.trim && mv $c.trim $c
		p=$($GREP -E '^p=' mkfile | cut -d= -f2)
		t=$p$c
		$GREP -q "^9$c:" mkfile && t=9$c	# ppc names its kernels outright
		rm -f $t init.h reboot.h *.$C ../boot/*.$C ../boot/libboot.a$C
		if mk CONF=$c $t > $LOG/$O-$c.log 2>&1 && [ -f $t ]; then
			echo "ok   $dc: $(stat -c %s $t) bytes"
		else
			echo "FAIL $dc: see $LOG/$O-$c.log"
			fail=1
		fi
	done
	exit ${fail:-0}
	)
}

prepare
status=0
echo "$ARCHS" | while read O C KERNS; do
	[ -n "$O" ] || continue
	if [ $# -gt 0 ]; then
		case " $* " in *" $O "*) ;; *) continue;; esac
	fi
	arch $O $C $KERNS || exit 1
done || status=1
exit $status
