#!/bin/sh
# Builds guest/gathertest.dol, which tests the write-gather pipe when it is aimed at memory.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -mcpu=750 -meabi -msoft-float -Wa,-mgekko -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-Ttext-segment=0x80004000,-Tbench.ld gathertest.c -lgcc -o /tmp/t.elf
elf2dol /tmp/t.elf gathertest.dol'
python3 pad.py gathertest.dol
