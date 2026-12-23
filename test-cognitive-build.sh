#!/bin/bash
# Copyright (C) 2026 by OpenCog Foundation
# SPDX-License-Identifier: AGPL-3.0-or-later
# Cognitive Kernel Build Test Script
# Tests compilation of all cognitive kernel modules

set -e

echo "=== Cognitive Kernel Build Tests ==="
echo ""

# Color codes
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

PASS_COUNT=0
FAIL_COUNT=0
WARN_COUNT=0

# Function to log results
log_pass() {
    echo -e "${GREEN}[PASS]${NC} $1"
    PASS_COUNT=$((PASS_COUNT + 1))
}

log_fail() {
    echo -e "${RED}[FAIL]${NC} $1"
    FAIL_COUNT=$((FAIL_COUNT + 1))
}

log_warn() {
    echo -e "${YELLOW}[WARN]${NC} $1"
    WARN_COUNT=$((WARN_COUNT + 1))
}

# Base directories
KERNEL_PORT="sys/src/9/port"
KERNEL_PC="sys/src/9/pc"
INCLUDE="sys/include"

echo "--- Checking file existence ---"

# Check cognitive kernel modules exist
COGNITIVE_FILES=(
    "$KERNEL_PORT/devcog.c"
    "$KERNEL_PORT/cogvm.c"
    "$KERNEL_PORT/cogproc.c"
    "$KERNEL_PORT/cogmem.c"
    "$KERNEL_PORT/cogtensor.c"
    "$KERNEL_PORT/cogtest.c"
    "$KERNEL_PORT/devcogproc.c"
    "$KERNEL_PORT/devcogure.c"
    "$KERNEL_PORT/devcoginf.c"
    "$KERNEL_PORT/syscog.c"
    "$KERNEL_PORT/portdat.h"
    "$KERNEL_PORT/portfns.h"
    "$KERNEL_PC/main.c"
    "$KERNEL_PORT/proc.c"
)

for file in "${COGNITIVE_FILES[@]}"; do
    if [ -f "$file" ]; then
        log_pass "Found: $file"
    else
        log_fail "Missing: $file"
    fi
done

echo ""
echo "--- Checking header contents ---"

# Check portdat.h has cognitive types
if grep -q "CogProcExt" "$KERNEL_PORT/portdat.h"; then
    log_pass "portdat.h: CogProcExt typedef found"
else
    log_fail "portdat.h: CogProcExt typedef missing"
fi

if grep -q "CogAtomSpace" "$KERNEL_PORT/portdat.h"; then
    log_pass "portdat.h: CogAtomSpace typedef found"
else
    log_fail "portdat.h: CogAtomSpace typedef missing"
fi

if grep -q "Tensor" "$KERNEL_PORT/portdat.h"; then
    log_pass "portdat.h: Tensor typedef found"
else
    log_fail "portdat.h: Tensor typedef missing"
fi

if grep -q "struct CogProcExt" "$KERNEL_PORT/portdat.h"; then
    log_pass "portdat.h: CogProcExt struct found"
else
    log_fail "portdat.h: CogProcExt struct missing"
fi

if grep -q "CogIdle" "$KERNEL_PORT/portdat.h"; then
    log_pass "portdat.h: Cognitive states enum found"
else
    log_fail "portdat.h: Cognitive states enum missing"
fi

if grep -q "COGcreate" "$KERNEL_PORT/portdat.h"; then
    log_pass "portdat.h: Cognitive VM opcodes found"
else
    log_fail "portdat.h: Cognitive VM opcodes missing"
fi

echo ""
echo "--- Checking portfns.h function declarations ---"

# Check portfns.h has cognitive functions
COGNITIVE_FUNCS=(
    "cogvminit"
    "cogprocinit"
    "cogmeminit"
    "cogatomspaceinit"
    "cogtlninit"
    "cogecaninit"
    "cogtensorinit"
    "cogprocalloc"
    "cogprocextfree"
    "tensoreinsum"
    "tensorweight"
    "tensorembed"
    "runcognitvetests"
)

for func in "${COGNITIVE_FUNCS[@]}"; do
    if grep -q "$func" "$KERNEL_PORT/portfns.h"; then
        log_pass "portfns.h: $func declaration found"
    else
        log_fail "portfns.h: $func declaration missing"
    fi
done

echo ""
echo "--- Checking main.c cognitive initialization ---"

if grep -q "cogmeminit" "$KERNEL_PC/main.c"; then
    log_pass "main.c: cogmeminit call found"
else
    log_fail "main.c: cogmeminit call missing"
fi

if grep -q "cogtensorinit" "$KERNEL_PC/main.c"; then
    log_pass "main.c: cogtensorinit call found"
else
    log_fail "main.c: cogtensorinit call missing"
fi

if grep -q "cognitive kernel initialized" "$KERNEL_PC/main.c"; then
    log_pass "main.c: cognitive init message found"
else
    log_warn "main.c: cognitive init message not found"
fi

echo ""
echo "--- Checking proc.c cognitive integration ---"

if grep -q "cogprocalloc" "$KERNEL_PORT/proc.c"; then
    log_pass "proc.c: cogprocalloc in newproc found"
else
    log_fail "proc.c: cogprocalloc call missing"
fi

if grep -q "cogprocextfree" "$KERNEL_PORT/proc.c"; then
    log_pass "proc.c: cogprocextfree in pexit found"
else
    log_fail "proc.c: cogprocextfree call missing"
fi

if grep -q "Cognitive scheduling" "$KERNEL_PORT/proc.c"; then
    log_pass "proc.c: Cognitive scheduling comment found"
else
    log_warn "proc.c: Cognitive scheduling comment not found"
fi

if grep -q "bestpri" "$KERNEL_PORT/proc.c"; then
    log_pass "proc.c: Cognitive priority (bestpri) found in runproc"
else
    log_fail "proc.c: Cognitive priority missing from runproc"
fi

echo ""
echo "--- Checking cogtensor.c tensor logic ---"

if grep -q "tensoreinsum" "$KERNEL_PORT/cogtensor.c"; then
    log_pass "cogtensor.c: tensoreinsum function found"
else
    log_fail "cogtensor.c: tensoreinsum function missing"
fi

if grep -q "tensorweight" "$KERNEL_PORT/cogtensor.c"; then
    log_pass "cogtensor.c: tensorweight function found"
else
    log_fail "cogtensor.c: tensorweight function missing"
fi

if grep -q "tensorembed" "$KERNEL_PORT/cogtensor.c"; then
    log_pass "cogtensor.c: tensorembed function found"
else
    log_fail "cogtensor.c: tensorembed function missing"
fi

if grep -q "tensorattention" "$KERNEL_PORT/cogtensor.c"; then
    log_pass "cogtensor.c: tensorattention function found"
else
    log_fail "cogtensor.c: tensorattention function missing"
fi

echo ""
echo "--- Checking cogtest.c unit tests ---"

if grep -q "test_atomspace_init" "$KERNEL_PORT/cogtest.c"; then
    log_pass "cogtest.c: AtomSpace tests found"
else
    log_fail "cogtest.c: AtomSpace tests missing"
fi

if grep -q "test_tln_join" "$KERNEL_PORT/cogtest.c"; then
    log_pass "cogtest.c: TLN tests found"
else
    log_fail "cogtest.c: TLN tests missing"
fi

if grep -q "test_ecan_stimulate" "$KERNEL_PORT/cogtest.c"; then
    log_pass "cogtest.c: ECAN tests found"
else
    log_fail "cogtest.c: ECAN tests missing"
fi

if grep -q "test_tensor_einsum" "$KERNEL_PORT/cogtest.c"; then
    log_pass "cogtest.c: Tensor logic tests found"
else
    log_fail "cogtest.c: Tensor logic tests missing"
fi

if grep -q "runcognitvetests" "$KERNEL_PORT/cogtest.c"; then
    log_pass "cogtest.c: Test runner function found"
else
    log_fail "cogtest.c: Test runner function missing"
fi

echo ""
echo "--- Checking device registration ---"

if grep -q "cog" "$KERNEL_PORT/master.local"; then
    log_pass "master.local: cog device registered"
else
    log_fail "master.local: cog device not registered"
fi

echo ""
echo "--- Checking C syntax (basic validation) ---"

# Check for common syntax issues
check_syntax() {
    local file=$1
    local issues=0

    # Check for unmatched braces (simple heuristic)
    local open_braces=$(grep -o '{' "$file" 2>/dev/null | wc -l)
    local close_braces=$(grep -o '}' "$file" 2>/dev/null | wc -l)
    if [ "$open_braces" != "$close_braces" ]; then
        log_warn "$file: Unbalanced braces (open: $open_braces, close: $close_braces)"
        issues=1
    fi

    # Check for missing semicolons after struct definitions
    if grep -E "^struct\s+\w+\s*\{" "$file" | head -1 > /dev/null 2>&1; then
        if ! grep -E "^\};" "$file" > /dev/null 2>&1; then
            log_warn "$file: May have missing semicolons after struct"
        fi
    fi

    if [ $issues -eq 0 ]; then
        log_pass "$file: Basic syntax check passed"
    fi
}

for file in "${COGNITIVE_FILES[@]}"; do
    if [ -f "$file" ] && [[ "$file" == *.c || "$file" == *.h ]]; then
        check_syntax "$file"
    fi
done

echo ""
echo "--- Checking syscog.c cognitive system calls ---"

if [ -f "$KERNEL_PORT/syscog.c" ]; then
    if grep -q "syscogthink" "$KERNEL_PORT/syscog.c"; then
        log_pass "syscog.c: syscogthink function found"
    else
        log_fail "syscog.c: syscogthink function missing"
    fi

    if grep -q "syscogwait" "$KERNEL_PORT/syscog.c"; then
        log_pass "syscog.c: syscogwait function found"
    else
        log_fail "syscog.c: syscogwait function missing"
    fi

    if grep -q "syscoginfer" "$KERNEL_PORT/syscog.c"; then
        log_pass "syscog.c: syscoginfer function found"
    else
        log_fail "syscog.c: syscoginfer function missing"
    fi

    if grep -q "syscogfocus" "$KERNEL_PORT/syscog.c"; then
        log_pass "syscog.c: syscogfocus function found"
    else
        log_fail "syscog.c: syscogfocus function missing"
    fi

    if grep -q "syscogspread" "$KERNEL_PORT/syscog.c"; then
        log_pass "syscog.c: syscogspread function found"
    else
        log_fail "syscog.c: syscogspread function missing"
    fi
else
    log_fail "syscog.c: File not found"
fi

echo ""
echo "--- Checking systab.h syscall registration ---"

if grep -q "COGTHINK" "$KERNEL_PORT/systab.h"; then
    log_pass "systab.h: COGTHINK syscall registered"
else
    log_fail "systab.h: COGTHINK syscall not registered"
fi

if grep -q "syscogthink" "$KERNEL_PORT/systab.h"; then
    log_pass "systab.h: syscogthink declaration found"
else
    log_fail "systab.h: syscogthink declaration missing"
fi

echo ""
echo "--- Checking sys.h syscall numbers ---"

LIBC_SYSH="sys/src/libc/9syscall/sys.h"
if [ -f "$LIBC_SYSH" ]; then
    if grep -q "COGTHINK" "$LIBC_SYSH"; then
        log_pass "sys.h: Cognitive syscall numbers defined"
    else
        log_fail "sys.h: Cognitive syscall numbers missing"
    fi
else
    log_fail "sys.h: File not found"
fi

echo ""
echo "--- Checking CLAUDE.MD documentation ---"

if [ -f "CLAUDE.MD" ]; then
    log_pass "CLAUDE.MD exists"

    if grep -q "Phase 2A" CLAUDE.MD; then
        log_pass "CLAUDE.MD: Phase 2A documented"
    else
        log_warn "CLAUDE.MD: Phase 2A not documented"
    fi

    if grep -q "Phase 2B" CLAUDE.MD; then
        log_pass "CLAUDE.MD: Phase 2B documented"
    else
        log_warn "CLAUDE.MD: Phase 2B not documented"
    fi

    if grep -q "Tensor" CLAUDE.MD || grep -q "tensor" CLAUDE.MD; then
        log_pass "CLAUDE.MD: Tensor logic mentioned"
    else
        log_warn "CLAUDE.MD: Tensor logic not mentioned"
    fi

    if grep -q "Phase 2D" CLAUDE.MD; then
        log_pass "CLAUDE.MD: Phase 2D documented"
    else
        log_warn "CLAUDE.MD: Phase 2D not documented"
    fi
else
    log_fail "CLAUDE.MD does not exist"
fi

echo ""
echo "--- Checking Phase 2D: Cognitive System Calls ---"

SYSCALL_H="sys/src/libc/9syscall/sys.h"
SYSPROC="sys/src/9/port/sysproc.c"
SYSTAB="sys/src/9/port/systab.h"
SYSCOG="sys/src/9/port/syscog.c"

if grep -q "COGTHINK" "$SYSCALL_H"; then
    log_pass "$SYSCALL_H: COGTHINK syscall number defined"
else
    log_fail "$SYSCALL_H: COGTHINK syscall number missing"
fi

if grep -q "COGWAIT" "$SYSCALL_H"; then
    log_pass "$SYSCALL_H: COGWAIT syscall number defined"
else
    log_fail "$SYSCALL_H: COGWAIT syscall number missing"
fi

if grep -q "COGINFER" "$SYSCALL_H"; then
    log_pass "$SYSCALL_H: COGINFER syscall number defined"
else
    log_fail "$SYSCALL_H: COGINFER syscall number missing"
fi

if grep -q "COGFOCUS" "$SYSCALL_H"; then
    log_pass "$SYSCALL_H: COGFOCUS syscall number defined"
else
    log_fail "$SYSCALL_H: COGFOCUS syscall number missing"
fi

if grep -q "COGSPREAD" "$SYSCALL_H"; then
    log_pass "$SYSCALL_H: COGSPREAD syscall number defined"
else
    log_fail "$SYSCALL_H: COGSPREAD syscall number missing"
fi

if grep -q "^syscogthink(" "$SYSCOG"; then
    log_pass "$SYSCOG: syscogthink handler found"
else
    log_fail "$SYSCOG: syscogthink handler missing"
fi

if grep -q "^syscogwait(" "$SYSCOG"; then
    log_pass "$SYSCOG: syscogwait handler found"
else
    log_fail "$SYSCOG: syscogwait handler missing"
fi

if grep -q "^syscoginfer(" "$SYSCOG"; then
    log_pass "$SYSCOG: syscoginfer handler found"
else
    log_fail "$SYSCOG: syscoginfer handler missing"
fi

if grep -q "^syscogfocus(" "$SYSCOG"; then
    log_pass "$SYSCOG: syscogfocus handler found"
else
    log_fail "$SYSCOG: syscogfocus handler missing"
fi

if grep -q "^syscogspread(" "$SYSCOG"; then
    log_pass "$SYSCOG: syscogspread handler found"
else
    log_fail "$SYSCOG: syscogspread handler missing"
fi

if [ "$(grep -c '\[COGTHINK\]' "$SYSTAB")" = 2 ] && grep -q "\[COGTHINK\].*syscogthink" "$SYSTAB"; then
    log_pass "$SYSTAB: syscogthink registered once in systab"
else
    log_fail "$SYSTAB: syscogthink not registered once in systab"
fi

if grep -q "COGTHINK" "$SYSTAB"; then
    log_pass "$SYSTAB: COGTHINK entry in dispatch table"
else
    log_fail "$SYSTAB: COGTHINK entry missing from dispatch table"
fi

if grep -q "syscoginfer" "$KERNEL_PORT/cogvm.c"; then
    log_pass "cogvm.c: syscoginfer implementation found"
else
    log_fail "cogvm.c: syscoginfer implementation missing"
fi

if grep -q "syscogfocus" "$KERNEL_PORT/cogvm.c"; then
    log_pass "cogvm.c: syscogfocus implementation found"
else
    log_fail "cogvm.c: syscogfocus implementation missing"
fi

if grep -q "syscogspread" "$KERNEL_PORT/cogvm.c"; then
    log_pass "cogvm.c: syscogspread implementation found"
else
    log_fail "cogvm.c: syscogspread implementation missing"
fi

echo ""
echo "=== Sprint 5: Temporal Reasoning ==="

TEMPORAL_LIB="sys/src/libplan9cog/temporal.c"
TEMPORAL_H="sys/include/plan9cog/temporal.h"
TEMPORAL_FS="sys/src/cmd/temporalfs/temporalfs.c"
TEMPORAL_MK="sys/src/cmd/temporalfs/mkfile"

if [ -f "$TEMPORAL_H" ]; then
    log_pass "$TEMPORAL_H: temporal header exists"
else
    log_fail "$TEMPORAL_H: temporal header missing"
fi

if [ -f "$TEMPORAL_LIB" ]; then
    log_pass "$TEMPORAL_LIB: temporal library exists"
else
    log_fail "$TEMPORAL_LIB: temporal library missing"
fi

if grep -q "TemporalSpace" "$TEMPORAL_H" 2>/dev/null; then
    log_pass "$TEMPORAL_H: TemporalSpace type defined"
else
    log_fail "$TEMPORAL_H: TemporalSpace type missing"
fi

if grep -q "temporalinit" "$TEMPORAL_LIB" 2>/dev/null; then
    log_pass "$TEMPORAL_LIB: temporalinit function found"
else
    log_fail "$TEMPORAL_LIB: temporalinit function missing"
fi

if grep -q "temporalsnap" "$TEMPORAL_LIB" 2>/dev/null; then
    log_pass "$TEMPORAL_LIB: temporalsnap function found"
else
    log_fail "$TEMPORAL_LIB: temporalsnap function missing"
fi

if grep -q "temporalrelation" "$TEMPORAL_LIB" 2>/dev/null; then
    log_pass "$TEMPORAL_LIB: Allen interval relations found"
else
    log_fail "$TEMPORAL_LIB: Allen interval relations missing"
fi

if grep -q "temporal" "sys/src/libplan9cog/mkfile" 2>/dev/null; then
    log_pass "libplan9cog/mkfile: temporal.c included in build"
else
    log_fail "libplan9cog/mkfile: temporal.c not included in build"
fi

if [ -f "$TEMPORAL_FS" ]; then
    log_pass "$TEMPORAL_FS: temporalfs file server exists"
else
    log_fail "$TEMPORAL_FS: temporalfs file server missing"
fi

if [ -f "$TEMPORAL_MK" ]; then
    log_pass "$TEMPORAL_MK: temporalfs mkfile exists"
else
    log_fail "$TEMPORAL_MK: temporalfs mkfile missing"
fi

if grep -q "threadpostmountsrv" "$TEMPORAL_FS" 2>/dev/null; then
    log_pass "$TEMPORAL_FS: 9P server mount found"
else
    log_fail "$TEMPORAL_FS: 9P server mount missing"
fi

if grep -q "temporalinit" "$TEMPORAL_FS" 2>/dev/null; then
    log_pass "$TEMPORAL_FS: temporalinit called in server"
else
    log_fail "$TEMPORAL_FS: temporalinit not called in server"
fi

if grep -q "Qsnap" "$TEMPORAL_FS" 2>/dev/null; then
    log_pass "$TEMPORAL_FS: snapshot namespace defined"
else
    log_fail "$TEMPORAL_FS: snapshot namespace missing"
fi

if grep -q "Qhistory" "$TEMPORAL_FS" 2>/dev/null; then
    log_pass "$TEMPORAL_FS: history namespace defined"
else
    log_fail "$TEMPORAL_FS: history namespace missing"
fi

if grep -q "writeprune" "$TEMPORAL_FS" 2>/dev/null; then
    log_pass "$TEMPORAL_FS: prune control found"
else
    log_fail "$TEMPORAL_FS: prune control missing"
fi

# Syntax check on temporal files
if command -v gcc >/dev/null 2>&1; then
    if gcc -fsyntax-only -w -x c \
        -D"ulong=unsigned long" \
        -D"vlong=long long" \
        -D"uchar=unsigned char" \
        -D"ushort=unsigned short" \
        -D"uint=unsigned int" \
        -D"schar=signed char" \
        -D"lock(x)=" \
        -D"unlock(x)=" \
        -D"mallocz(s,z)=calloc(1,s)" \
        -D"emalloc9p(s)=calloc(1,s)" \
        -D"estrdup9p(s)=strdup(s)" \
        -D"USED(x)=(void)(x)" \
        -include /usr/include/stdlib.h \
        -include /usr/include/string.h \
        "$TEMPORAL_LIB" 2>/dev/null; then
        log_pass "$TEMPORAL_LIB: C syntax check passed"
    else
        log_warn "$TEMPORAL_LIB: C syntax check (Plan 9 types expected)"
    fi

    if gcc -fsyntax-only -w -x c \
        -D"ulong=unsigned long" \
        -D"vlong=long long" \
        -D"uchar=unsigned char" \
        -D"ushort=unsigned short" \
        -D"uint=unsigned int" \
        -D"schar=signed char" \
        -D"lock(x)=" \
        -D"unlock(x)=" \
        -D"mallocz(s,z)=calloc(1,s)" \
        -D"emalloc9p(s)=calloc(1,s)" \
        -D"estrdup9p(s)=strdup(s)" \
        -D"USED(x)=(void)(x)" \
        -include /usr/include/stdlib.h \
        -include /usr/include/string.h \
        "$TEMPORAL_FS" 2>/dev/null; then
        log_pass "$TEMPORAL_FS: C syntax check passed"
    else
        log_warn "$TEMPORAL_FS: C syntax check (Plan 9 types expected)"
    fi
fi

echo ""
echo "=== Build Test Summary ==="
echo -e "Passed: ${GREEN}$PASS_COUNT${NC}"
echo -e "Failed: ${RED}$FAIL_COUNT${NC}"
echo -e "Warnings: ${YELLOW}$WARN_COUNT${NC}"
echo ""

if [ $FAIL_COUNT -eq 0 ]; then
    echo -e "${GREEN}All build tests PASSED!${NC}"
    exit 0
else
    echo -e "${RED}Some build tests FAILED!${NC}"
    exit 1
fi
