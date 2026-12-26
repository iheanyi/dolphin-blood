#!/bin/sh
# Builds guest/mmutest.dol, which tests address translation and exceptions.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -mcpu=750 -Wa,-mgekko -meabi -msoft-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-Ttext-segment=0x80004000,-Tbench.ld mmutest.c -lgcc -o /tmp/t.elf
elf2dol /tmp/t.elf mmutest.dol'
python3 pad.py mmutest.dol
