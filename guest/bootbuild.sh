#!/bin/sh
# Builds guest/boottest.dol and, for each region, a disc image of it: what a program finds when it starts.
# Linked without file headers, which the other tests load over low memory. Needs guest/apploader.bin from discbuild.sh.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -mcpu=750 -meabi -msoft-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,-n,-z,max-page-size=32,-Tbench.ld boottest.c -lgcc -o /tmp/t.elf
elf2dol /tmp/t.elf boottest.dol'
python3 pad.py boottest.dol
for r in E J P; do python3 mkdisc.py apploader.bin boottest.dol boot$r.iso $r; done
