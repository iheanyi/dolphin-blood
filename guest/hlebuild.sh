#!/bin/sh
# Builds guest/hletest.dol and guest/hleback.dol. Usage: guest/hlebuild.sh [ROUNDS [ONLY]]
# With ONLY, builds guest/hleone.dol, which prints every value of that checksum.
set -e
cd "$(dirname "$0")"
OUT=hletest; [ -n "$2" ] && OUT=hleone
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -DROUNDS='"${1:-160}${2:+ -DONLY=$2}"' -O2 -mcpu=750 -meabi -msoft-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-Ttext-segment=0x80004000,-Tbench.ld hletest.c -lgcc -o /tmp/t.elf
elf2dol /tmp/t.elf '"$OUT"'.dol
powerpc-eabi-gcc -O2 -mcpu=750 -meabi -msoft-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-Ttext-segment=0x80004000,-Tbench.ld hleback.c -lgcc -o /tmp/b.elf
elf2dol /tmp/b.elf hleback.dol'
python3 pad.py "$OUT.dol"
python3 pad.py hleback.dol
