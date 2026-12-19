#!/bin/bash
# The multiplication and division helpers of clang builds (mspabi.S) on
# mspdebug's simulator, against Python's results: 2,800 cases of 16-bit
# and 32-bit, signed and unsigned, with the edges (0, 1, -1, -32768, ...).
#
# Needs clang, binutils for msp430 (CROSS, default msp430-), mspdebug and
# python3. From the repository: bash targets/ls30/test/mspabi_test.sh

set -e
cd "$(dirname "$0")"
CROSS=${CROSS:-msp430-}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

python3 - "$T/vec.h" <<'PY'
import random, sys
random.seed(7)
def s16(x):
    x &= 0xFFFF
    return x - 0x10000 if x & 0x8000 else x
def tdiv(a, b):
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q
e16 = [0, 1, -1, 2, -2, 7, -7, 10, 100, -100, 0x7FFF, -0x8000, -0x7FFF, 255, 256, 30000, -30000]
e32 = [0, 1, 2, 10, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 0x10000, 0xFFFF, 1000000, 0xDEADBEEF]
v = []
while len(v) < 2800:
    a = s16(random.choice(e16) if random.random() < .3 else random.getrandbits(16))
    b = s16(random.choice(e16) if random.random() < .3 else random.getrandbits(16))
    v.append((0, a & 0xFFFF, b & 0xFFFF, (a * b) & 0xFFFF))
    if b:
        v.append((1, a & 0xFFFF, b & 0xFFFF, tdiv(a, b) & 0xFFFF))
        v.append((2, a & 0xFFFF, b & 0xFFFF, (a - b * tdiv(a, b)) & 0xFFFF))
        v.append((3, a & 0xFFFF, b & 0xFFFF, (a & 0xFFFF) // (b & 0xFFFF)))
        v.append((4, a & 0xFFFF, b & 0xFFFF, (a & 0xFFFF) % (b & 0xFFFF)))
    x = random.choice(e32) if random.random() < .3 else random.getrandbits(random.choice([8, 16, 24, 32]))
    y = random.choice(e32) if random.random() < .3 else random.getrandbits(random.choice([4, 8, 16, 24, 32]))
    v.append((5, x, y, (x * y) & 0xFFFFFFFF))
    if y:
        v.append((6, x, y, x // y))
        v.append((7, x, y, x % y))
v = v[:2800]
with open(sys.argv[1], 'w') as f:
    f.write('static const struct { unsigned char op; unsigned long a, b, r; } vec[] = {\n')
    f.writelines('{%d,%dUL,%dUL,%dUL},\n' % t for t in v)
    f.write('};\n')
PY

cat > "$T/t.c" <<'C'
#include "vec.h"
volatile unsigned int fails, done_n;
__attribute__((noinline)) void done(void) { for (;;) __asm__ volatile (""); }
int main(void) {   /* never returns: done() */
    fails = done_n = 0;
    for (unsigned int i = 0; i < sizeof(vec) / sizeof(vec[0]); i++) {
        unsigned long a = vec[i].a, b = vec[i].b, r = 0;
        switch (vec[i].op) {
        case 0: r = (unsigned int)((int)a * (int)b); break;
        case 1: r = (unsigned int)((int)a / (int)b); break;
        case 2: r = (unsigned int)((int)a % (int)b); break;
        case 3: r = (unsigned int)a / (unsigned int)b; break;
        case 4: r = (unsigned int)a % (unsigned int)b; break;
        case 5: r = a * b; break;
        case 6: r = a / b; break;
        case 7: r = a % b; break;
        }
        if (r != vec[i].r) fails++;
        done_n++;
    }
    done();
    return 0;
}
C
cat > "$T/s.S" <<'S'
        .section .text.reset, "ax"
        .global _reset
_reset: mov #0x3000, r1
        call #main
1:      jmp 1b
S
cat > "$T/t.ld" <<'L'
OUTPUT_ARCH(msp430)
ENTRY(_reset)
MEMORY { RAM (wx) : ORIGIN = 0x2000, LENGTH = 0x1000  ROM (rx) : ORIGIN = 0x4400, LENGTH = 0xBB80 }
SECTIONS { .text : { KEEP(*(.text.reset)) *(.text .text.*) } > ROM
  .rodata : { *(.rodata .rodata.*) } > ROM
  .bss (NOLOAD) : { *(.bss .bss.* COMMON) } > RAM AT > RAM }
L
clang --target=msp430 -O1 -ffreestanding -I"$T" -c -o "$T/t.o" "$T/t.c"
clang --target=msp430 -c -o "$T/s.o" "$T/s.S"
clang --target=msp430 -c -o "$T/m.o" ../mspabi.S
${CROSS}ld -T "$T/t.ld" -o "$T/t.elf" "$T/s.o" "$T/t.o" "$T/m.o"
sym() { ${CROSS}nm "$T/t.elf" | awk -v s="$1" '$3 == s { print "0x" $1 }'; }
out=$(mspdebug -q sim "prog $T/t.elf" "set PC $(sym _reset)" "setbreak $(sym done)" "run" \
	"md $(sym fails) 2" "md $(sym done_n) 2" 2>&1)
# the two words, from the memory dumps (the lines that start with their addresses)
word() { echo "$out" | awk -v a="$(printf '%05x:' "$1")" '$1 == a { print $3 $2; exit }'; }
f=$(word "$(sym fails)"); d=$(word "$(sym done_n)")
fails=$((0x$f)); done_n=$((0x$d))
echo "mspabi_test: $done_n cases, $fails wrong"
[ "$done_n" = 2800 ] && [ "$fails" = 0 ]
