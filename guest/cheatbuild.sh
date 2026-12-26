#!/bin/sh
# Builds guest/cheattest.dol, a disc of it and the codes for it. Needs guest/apploader.bin from discbuild.sh.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -mcpu=750 -meabi -msoft-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-n,-z,max-page-size=32,-Tbench.ld cheattest.c -lgcc -o /tmp/t.elf
elf2dol /tmp/t.elf cheattest.dol'
python3 pad.py cheattest.dol
python3 mkdisc.py apploader.bin cheattest.dol cheattest.iso E
python3 cheats.py > cheattest.ini
