#!/bin/sh
# Builds guest/fifotest.dol, which tests the graphics FIFO.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -mcpu=750 -meabi -msoft-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-Ttext-segment=0x80004000,-Tbench.ld fifotest.c -lgcc -o /tmp/t.elf
elf2dol /tmp/t.elf fifotest.dol'
python3 pad.py fifotest.dol
