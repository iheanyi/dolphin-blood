#!/bin/sh
# Builds guest/pgdraw.dol, and guest/pgtest.dol and a disc of it. Needs guest/apploader.bin from discbuild.sh.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -mcpu=750 -meabi -Wa,-mgekko -msoft-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-n,-z,max-page-size=32,-Tbench.ld pgtest.c -lgcc -o /tmp/t.elf
elf2dol /tmp/t.elf pgtest.dol
powerpc-eabi-gcc -O2 -DGEKKO -mogc -mcpu=750 -meabi -mhard-float -I$DEVKITPRO/libogc/include pgdraw.c -L$DEVKITPRO/libogc/lib/cube -logc -lm -o /tmp/d.elf
elf2dol /tmp/d.elf pgdraw.dol'
python3 pad.py pgtest.dol
python3 mkdisc.py apploader.bin pgtest.dol pgtest.iso E
