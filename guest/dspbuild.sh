#!/bin/sh
# Builds guest/dsptest.dol. Usage: guest/dspbuild.sh [PROGRAMS [ONLY]]  (FIRST=n skips programs)
# With ONLY, builds guest/dspone.dol, which runs that program and dumps it.
set -e
cd "$(dirname "$0")"
OUT=dsptest; [ -n "$2" ] && OUT=dspone
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -DFIRST='"${FIRST:-0}"' -DPROGRAMS='"${1:-4096}${2:+ -DONLY=$2}"' -O2 -mcpu=750 -meabi -msoft-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-Ttext-segment=0x80004000,-Tbench.ld dsptest.c -lgcc -o /tmp/t.elf
elf2dol /tmp/t.elf '"$OUT"'.dol'
python3 pad.py "$OUT.dol"
