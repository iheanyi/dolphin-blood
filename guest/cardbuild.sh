#!/bin/sh
# Builds guest/cardtest.dol, which tests memory cards, and its disc.
# Linked without file headers, which the other tests load over low memory. Needs guest/apploader.bin from discbuild.sh.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -mcpu=750 -meabi -msoft-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-n,-z,max-page-size=32,-Tbench.ld cardtest.c -lgcc -o /tmp/t.elf
elf2dol /tmp/t.elf cardtest.dol'
python3 pad.py cardtest.dol
python3 mkdisc.py apploader.bin cardtest.dol cardtest.iso E
