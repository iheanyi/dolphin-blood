#!/bin/sh
# Builds guest/dbgtest.dol and guest/dbgtest.elf, the same program with its symbols, for the debugger's checks.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -mcpu=750 -meabi -mhard-float -Wa,-mgekko -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-Ttext-segment=0x80004000,-Tbench.ld dbgtest.c -lgcc -o dbgtest.elf
elf2dol dbgtest.elf dbgtest.dol
powerpc-eabi-objdump -d dbgtest.elf > /tmp/d; grep -A12 "<hot>:\|<leaf>:" /tmp/d'
python3 pad.py dbgtest.dol
