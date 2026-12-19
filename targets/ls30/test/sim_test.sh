#!/bin/bash
# The LS30 firmware on mspdebug's simulator (CPU and memory, no
# peripherals): test/session.bas is typed at the console of a build with
# LS30_SIM, and what it prints is compared with the Linux build of the
# interpreter with the same options. Files go through the LS30's FRAM file
# store (fstore.c), on the simulated FRAM.
#
# Needs clang, binutils for msp430 (CROSS, default msp430-), mspdebug and
# python3. From the repository: bash targets/ls30/test/sim_test.sh

set -e
cd "$(dirname "$0")/.."
CROSS=${CROSS:-msp430-}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
OPTS="-DHW_PINS=8 -DHW_PROG_MODE -DSECHS_PROGRAM -DHW_PWM"

# the session as a C string: lines end with CR, as typed
python3 - test/session.bas "$T/sim_in.c" <<'PY'
import sys
s = open(sys.argv[1]).read().replace('\n', '\r')
c = ''.join('\\%03o' % ord(ch) if ch in '"\\\r' else ch for ch in s)
open(sys.argv[2], 'w').write('__attribute__((section(".sim"))) const char sim_in[] = "%s";\n' % c)
PY
clang --target=msp430 -c -o "$T/sim_in.o" "$T/sim_in.c"
make -s O="$T/obj" TARGET="$T/ls30sim" TOOLCHAIN=clang CROSS="$CROSS" \
	EXTRA=-DLS30_SIM EXTRA_OBJ="$T/sim_in.o" "$T/ls30sim.elf" >/dev/null

sym() { ${CROSS}nm "$T/ls30sim.elf" | awk -v s="$1" '$3 == s { print "0x" $1 }'; }
# the peripheral registers read 0 (the simulator fills its memory with
# 0xFF, which the rescue window would take for an I2C start at 0x48)
mspdebug -q sim "prog $T/ls30sim.elf" "fill 0 0x1000 0" "set PC $(sym _reset)" \
	"setbreak $(sym sim_done)" "run" \
	"hexout $(sym sim_out_n) 2 $T/n.hex" "hexout $(sym sim_out) 1200 $T/out.hex" \
	> "$T/mspdebug.log" 2>&1 || { cat "$T/mspdebug.log"; exit 1; }
grep -q 'sim_done' "$T/mspdebug.log" || { tail -20 "$T/mspdebug.log"; echo "sim_test: did not reach sim_done"; exit 1; }

# the reference: the Linux build, files in an empty directory
echo 'void hw_prog_mode(void) {}' > "$T/boot.c"     # BOOT is not typed here
gcc -std=gnu99 -O1 -DTARGET_LINUX $OPTS -o "$T/basic" ../../basic.c "$T/boot.c"
mkdir "$T/files"
(cd "$T/files" && "$T/basic" < "$OLDPWD/test/session.bas") > "$T/linux.txt"

python3 - "$T" <<'PY'
import sys, re
t = sys.argv[1]
def hexbytes(path):
    out = {}
    for l in open(path):
        l = l.strip()
        if not l.startswith(':') or l[7:9] != '00': continue
        n, a = int(l[1:3], 16), int(l[3:7], 16)
        for i in range(n): out[a + i] = int(l[9 + 2 * i:11 + 2 * i], 16)
    return bytes(out[k] for k in sorted(out))
n = int.from_bytes(hexbytes(t + '/n.hex')[:2], 'little')
sim = hexbytes(t + '/out.hex')[:n].decode('latin-1')
def norm(s):
    lines = []
    for l in s.replace('\r', '').split('\n'):
        l = re.sub(r'^(> )+', '', l)
        if l.strip() in ('', '>', '///'): continue
        lines.append(l.rstrip())
    return lines
a, b = norm(sim), norm(open(t + '/linux.txt', encoding='latin-1').read())
if a == b:
    print('sim_test: the LS30 build printed the same %d lines as the Linux build' % len(a))
    sys.exit(0)
import difflib
print('\n'.join(difflib.unified_diff(b, a, 'linux', 'ls30 (simulator)', lineterm='')))
sys.exit(1)
PY
