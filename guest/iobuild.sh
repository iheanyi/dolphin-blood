#!/bin/sh
# Builds guest/iotest.dol, which tests the expansion, serial and video interfaces. OPS=n sets how many
# random memory card operations it runs.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -DOPS='"${OPS:-160}"' -O2 -mcpu=750 -meabi -msoft-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-Ttext-segment=0x80004000,-Tbench.ld iotest.c -lgcc -o /tmp/t.elf
elf2dol /tmp/t.elf iotest.dol'
python3 pad.py iotest.dol
