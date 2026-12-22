#!/bin/bash
#
# Boot the Raspberry Pi kernel (sys/src/9/bcm, configuration pi) on QEMU's
# Raspberry Pi A+ (raspi1ap, BCM2835, ARM1176) and check that the cognitive
# kernel starts: it must print "cognitive kernel initialized", and with
# SELFTEST=1 it also runs the cognitive unit tests (port/cogtest.c) at boot,
# which must pass.
#
# QEMU's own raspi boot puts a raw kernel at 0x10000, but 9pi is linked to
# run from 0x8000, where the Pi firmware puts kernel.img; so the generic
# loader places it there and starts the CPU at it, and puts plan9.ini at
# 0x100 (CONFADDR), which the kernel reads as text when it finds no ATAGs.
# The console is the mini UART, QEMU's second serial port.
#
# Run build-and-boot.sh first: this script reuses its toolchain and tree
# under $WORK, and builds the arm kernels with link-all.sh.  Needs
# qemu-system-arm.
#
# usage: SELFTEST=1 tests/kernel-qemu/pi-boot.sh
#
# Copyright (C) 2026 by OpenCog Foundation
# SPDX-License-Identifier: AGPL-3.0-or-later

set -u
REPO=${REPO:-$(cd "$(dirname "$0")/../.." && pwd)}
WORK=${WORK:-$HOME/p9build}
WAIT=${WAIT:-180}
SELFTEST=${SELFTEST:-}
D=$WORK/root
LOG=$WORK/logs/pi
B=$D/sys/src/9/bcm
SED=/usr/bin/sed
die() { echo "pi-boot: $*" >&2; exit 1; }
[ -d $B ] || die "run build-and-boot.sh first"
command -v qemu-system-arm > /dev/null || die "qemu-system-arm is not installed"
mkdir -p $LOG

echo "== Pi sources"
for f in $REPO/sys/src/9/bcm/*.[chs] $REPO/sys/src/9/bcm/pi $REPO/sys/src/9/bcm/picpu $REPO/sys/src/9/bcm/pifat; do
	tr -d '\r' < $f |
		$SED -E "s#(^|[[:space:]<\"=({:])/(sys|arm|lib)/#\1$D/\2/#g" > $B/$(basename $f)
done
for f in $REPO/sys/src/9/port/cog*.c $REPO/sys/src/9/port/syscog.c $REPO/sys/src/9/port/devcog.c \
		$REPO/sys/src/9/port/portfns.h $REPO/sys/src/9/port/portdat.h; do
	[ -f $f ] && tr -d '\r' < $f > $D/sys/src/9/port/$(basename $f)
done
if [ -n "$SELFTEST" ]; then
	# test build only: run the cognitive unit tests at boot
	$SED -i 's|^\(\s*\)print("cognitive kernel initialized\\n");|&\n\1runcognitvetests();|' $B/main.c
	$SED -i 's|^\tcog\t\tcogatom cogmem cogproc cogtensor cogvm syscog$|& cogtest|' $B/pi $B/picpu $B/pifat
fi
# rebuild what the edits touch
for c in pi picpu pifat; do rm -f $B/$c.c $B/9$c; done
rm -f $B/*.5

echo "== arm kernels"
WORK=$WORK REPO=$REPO bash $REPO/tests/kernel-qemu/link-all.sh arm || die "link-all failed"
[ -f $B/9pi ] || die "no 9pi"

echo "== boot on raspi1ap"
printf 'console=0\n*nowdog=1\n\0' > $LOG/plan9.ini
rm -f $LOG/uart0.txt $LOG/uart1.txt
: > $LOG/uart1.txt
# -no-reboot: a panic or the watchdog ends the run instead of booting again
qemu-system-arm -M raspi1ap -no-reboot \
	-device loader,file=$LOG/plan9.ini,addr=0x100,force-raw=on \
	-device loader,file=$B/9pi,addr=0x8000,force-raw=on \
	-device loader,addr=0x8000,cpu-num=0 \
	-display none -monitor none -serial file:$LOG/uart0.txt -serial file:$LOG/uart1.txt \
	> $LOG/qemu.log 2>&1 &
qpid=$!
# the emulated Pi is slow, and slower still on a busy host: wait for the
# boot to get past the cognitive kernel, up to $WAIT seconds
last='cognitive kernel initialized'
[ -n "$SELFTEST" ] && last='^Failed: '
for i in $(seq $WAIT); do
	tr -d '\r' < $LOG/uart1.txt | grep -q "$last" && break
	kill -0 $qpid 2> /dev/null || break
	sleep 1
done
sleep ${SETTLE:-10}	# let it run on past the tests
kill $qpid 2> /dev/null; wait $qpid 2> /dev/null
tr -d '\r' < $LOG/uart1.txt
fail=0
want=('Plan 9 from Bell Labs' 'cognitive kernel initialized')
[ -n "$SELFTEST" ] && want+=('All tests PASSED!')
for w in "${want[@]}"; do
	tr -d '\r' < $LOG/uart1.txt | grep -q "$w" || { echo "pi-boot: missing: $w"; fail=1; }
done
[ -n "$SELFTEST" ] && tr -d '\r' < $LOG/uart1.txt | grep -E '^(Tests run|Passed|Failed):'
[ $fail = 0 ] || die "checks failed: see $LOG/uart1.txt"
echo "pi-boot: ok"
