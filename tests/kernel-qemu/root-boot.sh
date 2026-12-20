#!/bin/bash
#
# Boot pccog with a root file system and run the cognitive checks from
# Plan 9 user space.  Builds a small Plan 9 userland (init, rc, sed, mount,
# bind and a few more, bzfs, and the native opencog server cogsrv/cog) with
# the real compilers, packs it into a root image served by bzfs from the
# kernel's bootdir, boots in QEMU with the console on the serial line, and
# checks what the root's /rc/bin/termrc reports:
#   - the kernel's TLN deduction through #Σ (0.9 x 0.8 = 0.72)
#   - cogsrv -t on the shared conformance script matches conform.out
#   - cogsrv mounted on /n/cog answers through the kernel's 9P client
#   - over QEMU's user network (RTL8139, 10.0.2.15), the guest mounts
#     cogfsd running on the host with classic 9P2000, lists it, writes an
#     atom, syncs a session, and the host reads that atom back
#
# The network check runs when $COGFSD is a cogfsd binary (by default
# ../cogfsd/build/cogfsd beside this repository).
#
# Run build-and-boot.sh first: this reuses its toolchain and tree in $WORK.
# The root image is stored uncompressed, because Inferno's 8c cannot
# preprocess bzlib.h; bzfs is built without its bzip2 step accordingly.
#
# usage: tests/kernel-qemu/root-boot.sh
#
# Copyright (C) 2026 by OpenCog Foundation
# SPDX-License-Identifier: AGPL-3.0-or-later

set -u
REPO=${REPO:-$(cd "$(dirname "$0")/../.." && pwd)}
PLAN9=${PLAN9:-$HOME/plan9port}
WORK=${WORK:-$HOME/p9build}
WAIT=${WAIT:-60}		# seconds to let the system run
COGFSD=${COGFSD:-$REPO/../cogfsd/build/cogfsd}
CPORT=${CPORT:-5645}		# cogfsd's port on the host
[ -x "$COGFSD" ] && NET=1 || NET=0
export PLAN9
D=$WORK/root
LOG=$WORK/logs
R=$WORK/rootfs
SED=/usr/bin/sed
GREP=/usr/bin/grep
TR=/usr/bin/tr
ULIBS='libc libbio libregexp libString libmp libsec libauthsrv libauth libip libthread lib9p'
die() { echo "root-boot: $*" >&2; exit 1; }
step() { echo "== $*"; }

p9env() {
	export objtype=386 cputype=386 ccroot=$D MKSHELL=rc
	export INCLUDE="$D/386/include $D/sys/include"
	export PATH=$D/p9bin:$PLAN9/bin:/usr/bin:/bin
}

rewrite() {	# CRs, MKSHELL and absolute paths, as build-and-boot.sh does
	find "$@" -type f -exec $SED -i 's/\r$//' {} +
	for f in $(find "$@" -type f -name mkfile); do
		head -1 $f | $GREP -q '^#!' || $SED -i '1i MKSHELL=rc' $f
	done
	# mkfiles: every absolute path; sources: only #include lines, so that
	# strings such as /lib/namespace stay Plan 9 paths
	find "$@" -type f -name 'mk*' ! -name '*.[chsy]' -exec $SED -i -E \
		-e "s#(^|[[:space:]<\"=({:])/(sys|386|lib)/#\1$D/\2/#g" \
		-e "s#(^|[[:space:]<\"=({:])/\\\$objtype/#\1$D/\$objtype/#g" {} +
	find "$@" -type f -name '*.[chsy]' -exec $SED -i -E \
		-e "/^#[[:space:]]*include/s#([<\"])/(sys|386)/#\1$D/\2/#g" {} +
}

sources() {
	step "user sources"
	S=$D/sys/src
	for l in $ULIBS; do rm -rf $S/$l; cp -r $REPO/sys/src/$l $S/; done
	rm -rf $S/cmd/u; mkdir -p $S/cmd/u
	cp -r $REPO/sys/src/cmd/rc $REPO/sys/src/cmd/opencog $S/cmd/u/
	mkdir -p $S/cmd/u/bzip2; cp -r $REPO/sys/src/cmd/bzip2/lib $S/cmd/u/bzip2/
	cp -r $REPO/sys/lib/dist/cmd/bzfs $S/cmd/u/
	mkdir -p $S/cmd/u/one
	for c in init echo cat ls cmp bind mount sed date srv; do cp $REPO/sys/src/cmd/$c.c $S/cmd/u/one/; done
	rewrite $(for l in $ULIBS; do echo $S/$l; done) $S/cmd/u
}

ulibs() {
	step "user libraries"
	(p9env
	for l in $ULIBS; do
		(cd $D/sys/src/$l && mk install > $LOG/lib.$l.log 2>&1) || die "$l failed: see $LOG/lib.$l.log"
	done) || exit 1
}

programs() {
	step "user programs"
	B=$WORK/rootbin; rm -rf $B; mkdir -p $B
	(p9env; set -e
	U=$D/sys/src/cmd/u
	cd $U/one
	for c in init echo cat ls cmp bind mount sed date srv; do
		8c -FTVw $c.c && 8l -o $B/$c $c.8 || exit 1
	done
	cd $U/rc
	yacc -d syn.y && cp y.tab.h x.tab.h
	for f in code exec getflags glob here io lex pcmd pfnc simple subr trap tree var havefork plan9; do
		8c -FTVw $f.c
	done
	8c -FTVw y.tab.c
	8l -o $B/rc *.8
	cd $U/bzfs
	# the root image is stored uncompressed: Inferno's 8c cannot preprocess bzlib.h
	$SED -i -e 's/unbflz(unbzip(/unbflz((/' -e 's/_unbzip(0, 1);/exits("no bunzip");/' mkext.c
	for f in mkext oramfs unbflz; do 8c -FTVw $f.c; done
	8l -o $B/bzfs mkext.8 oramfs.8 unbflz.8
	cd $U/opencog
	for f in atom sexp match tln shape ecan conv cogsrv cog; do 8c -FTVw $f.c; done
	8l -o $B/cogsrv cogsrv.8 atom.8 sexp.8 match.8 tln.8 shape.8 ecan.8 conv.8
	8l -o $B/cog cog.8 atom.8 sexp.8 match.8 tln.8 shape.8 ecan.8 conv.8
	) > $LOG/programs.log 2>&1 || { tail -20 $LOG/programs.log; die "programs failed: see $LOG/programs.log"; }
	ls $B
}

rootfs() {
	step "root file system"
	rm -rf $R; mkdir -p $R/386/bin $R/rc/lib $R/rc/bin $R/lib $R/usr/glenda/lib $R/usr/glenda/tmp \
		$R/tmp $R/mnt $R/n/cog $R/n/cogfsd $R/dev $R/env $R/proc $R/srv $R/fd $R/net $R/bin $R/root \
		$R/sys/src/cmd/opencog/test
	B=$WORK/rootbin
	cp $B/init $R/386/init
	for c in rc echo cat ls cmp bind mount sed date srv cogsrv cog; do cp $B/$c $R/386/bin/; done
	$TR -d '\r' < $REPO/rc/lib/rcmain > $R/rc/lib/rcmain
	for f in conform.cog conform.out; do
		$TR -d '\r' < $REPO/sys/src/cmd/opencog/test/$f > $R/sys/src/cmd/opencog/test/$f
	done
	cat > $R/lib/namespace <<'EOF'
mount -a #s/boot /root
bind -a /root /
bind #c /dev
bind #d /fd
bind -c #e /env
bind #p /proc
bind -c #s /srv
bind /$cputype/bin /bin
bind -a /rc/bin /bin
bind -c /usr/$user/tmp /tmp
cd /usr/$user
EOF
	echo '# nothing' > $R/usr/glenda/lib/profile
	cat > $R/rc/bin/termrc <<'EOF'
echo rootboot: termrc as $user
bind -a '#Σ' /dev
for(n in ka kb kc) echo create 7 $n >/dev/atomspace
a=`{sed -n 's/^atom ([0-9]+): type=7 name=ka .*/\1/p' /dev/atomspace}
b=`{sed -n 's/^atom ([0-9]+): type=7 name=kb .*/\1/p' /dev/atomspace}
c=`{sed -n 's/^atom ([0-9]+): type=7 name=kc .*/\1/p' /dev/atomspace}
echo link 8 $a $b >/dev/atomspace
ab=`{sed -n 's/^atom ([0-9]+): type=8 .*/\1/p' /dev/atomspace}
echo link 8 $b $c >/dev/atomspace
bc=`{sed -n 's/^atom ([0-9]+): type=8 .*/\1/p' /dev/atomspace | sed -n 2p}
echo setweight $ab 0.9 >/dev/atomspace
echo setweight $bc 0.8 >/dev/atomspace
echo deduction $ab $bc >/dev/tln
echo rootboot: kernel tln `{cat /dev/tln}
cogsrv -t /sys/src/cmd/opencog/test/conform.cog >/tmp/conform.got
if(cmp /tmp/conform.got /sys/src/cmd/opencog/test/conform.out) echo rootboot: opencog conformance ok
if not echo rootboot: opencog conformance FAILED
cogsrv
echo '(Inheritance (Concept "x") (Concept "y"))' >/n/cog/atoms
echo rootboot: mounted cogsrv atoms `{cat /n/cog/atoms}
EOF
	if [ $NET = 1 ]; then
		cat >> $R/rc/bin/termrc <<'EOF'
bind -a '#l0' /net
bind -a '#I0' /net
echo bind ether /net/ether0 >/net/ipifc/clone
echo add 10.0.2.15 255.255.255.0 >/net/ipifc/0/ctl
echo add 0 0 10.0.2.2 >/net/iproute
srv -n tcp!10.0.2.2!CPORT cogfsd /n/cogfsd
echo rootboot: cogfsd files `{ls /n/cogfsd}
echo '(Concept "fromplan9")' >/n/cogfsd/atoms
echo rootboot: cogfsd atoms `{cat /n/cogfsd/atoms}
s=`{cat /n/cogfsd/clone}
echo sync >/n/cogfsd/$s/ctl
echo rootboot: cogfsd session $s atoms `{cat /n/cogfsd/$s/atoms}
EOF
		$SED -i "s/CPORT/$CPORT/" $R/rc/bin/termrc
	fi
	echo 'echo rootboot: done' >> $R/rc/bin/termrc
	python3 - $R $WORK/bzroot <<'PY'
import os, sys, bz2, struct
root, out = sys.argv[1], sys.argv[2]
DMDIR = 0x80000000
arch = bytearray()
for d, dirs, files in os.walk(root):
    dirs.sort()
    rel = os.path.relpath(d, root)
    if rel != '.':
        arch += ('%s %o glenda glenda 0 0\n' % (rel, DMDIR | 0o775)).encode()
    for f in sorted(files):
        p = os.path.join(d, f)
        data = open(p, 'rb').read()
        name = os.path.relpath(p, root)
        mode = 0o775 if os.access(p, os.X_OK) else 0o664
        arch += ('%s %o glenda glenda 0 %d\n' % (name, mode, len(data))).encode() + data
arch += b'end of archive\n'
blz = b'BLZ\n' + struct.pack('>I', len(arch)) + struct.pack('>I', len(arch) | 0x80000000) + bytes(arch)
open(out, 'wb').write(b'bzfilesystem\n' + blz)
PY
	ls -l $WORK/bzroot
}

kernel() {
	step "kernel 9pccogroot"
	cd $D/sys/src/9/pc
	$TR -d '\r' < $REPO/sys/src/9/pc/pccog | $SED -E "s#(^|[[:space:]])/(sys|386|lib)/#\1$D/\2/#g" |
	awk -v bz=$WORK/bzroot -v fs=$WORK/rootbin/bzfs '
		/^boot$/ { print "boot boot /boot/bzroot"; next }
		/^bootdir/ { print; print "\tboot$CONF.out boot"; print "\t" fs " kfs"; print "\t" bz " bzroot"; skip=1; next }
		skip && /^\t/ { next }
		{ skip=0; print }' > pccogroot
	$TR -d '\r' < $REPO/sys/src/9/pc/main.c | $SED -E "s#(^|[[:space:]<\"])/(sys|386|lib)/#\1$D/\2/#g" > main.c
	# mksystab's sam step misbehaves under plan9port, and sources() just
	# renewed libc's sys.h: put the checked-in systab.h back, newer than it
	$TR -d '\r' < $REPO/sys/src/9/port/systab.h | $SED "s#\"/sys/#\"$D/sys/#" > ../port/systab.h
	touch -d "+1 hour" ../port/systab.h
	rm -f 9pccogroot *.8 ../boot/*.8 ../boot/libboot.a8 init.h reboot.h
	(p9env; mk CONF=pccogroot 9pccogroot > $LOG/kernel-root.log 2>&1) || die "kernel failed: see $LOG/kernel-root.log"
	python3 - 9pccogroot $WORK/9pccogroot.mb <<'PY'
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
	printf 'console=0 b115200\nnobootprompt=local\nuser=glenda\nether0=type=rtl8139\n\0' > $WORK/plan9.ini
	rm -f $LOG/serial.txt
	if [ $NET = 1 ]; then
		"$COGFSD" -l 127.0.0.1:$CPORT > $LOG/cogfsd.log 2>&1 &
		cpid=$!
		sleep 1
	fi
	timeout $WAIT qemu-system-i386 -kernel $WORK/9pccogroot.mb -m 256 -display none \
		-device loader,file=$WORK/plan9.ini,addr=0x1240,force-raw=on \
		-nic user,model=rtl8139 \
		-serial file:$LOG/serial.txt -monitor none > $LOG/qemu-root.log 2>&1
	if [ $NET = 1 ]; then
		# what the guest wrote, read back on the host
		hostatoms=$($PLAN9/bin/9p -a "tcp!127.0.0.1!$CPORT" read atoms 2>>$LOG/cogfsd.log)
		kill $cpid; wait $cpid 2>/dev/null
	fi
	$TR -d '\r' < $LOG/serial.txt | $GREP -v '^E820'
	fail=0
	for want in 'rootboot: termrc as glenda' 'rootboot: kernel tln deduction .* weight 0.7200' \
			'rootboot: opencog conformance ok' 'rootboot: mounted cogsrv atoms (Inheritance (Concept "x") (Concept "y"))' \
			'rootboot: done'; do
		$TR -d '\r' < $LOG/serial.txt | $GREP -q "$want" || { echo "root-boot: missing: $want"; fail=1; }
	done
	if [ $NET = 1 ]; then
		for want in 'rootboot: cogfsd files .*atoms.*clone.*ctl' 'rootboot: cogfsd atoms \(Concept "fromplan9"\)' \
				'rootboot: cogfsd session [0-9]+ atoms \(Concept "fromplan9"\)'; do
			$TR -d '\r' < $LOG/serial.txt | $GREP -Eq "$want" || { echo "root-boot: missing: $want"; fail=1; }
		done
		echo "host reads: $hostatoms"
		echo "$hostatoms" | $GREP -q 'Concept "fromplan9"' || { echo "root-boot: the host does not see the guest's atom"; fail=1; }
	else
		echo "root-boot: no cogfsd at $COGFSD: network check skipped"
	fi
	[ $fail = 0 ] || die "user-space checks failed: see $LOG/serial.txt"
	echo "root-boot: ok"
}

[ -x $WORK/inferno/Linux/386/bin/8l ] && [ -d $D/sys/src/9 ] || die "run build-and-boot.sh first"
sources
ulibs
programs
rootfs
kernel
boot
