#!/bin/sh
# Builds guest/sdtest.dol, which uses SD cards.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -mcpu=750 -meabi -mhard-float -mogc -DGEKKO -I$DEVKITPRO/libogc/include sdtest.c -L$DEVKITPRO/libogc/lib/cube -lfat -logc -lm -o /tmp/t.elf
powerpc-eabi-strip /tmp/t.elf
elf2dol /tmp/t.elf sdtest.dol'
