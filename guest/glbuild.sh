#!/bin/sh
# Builds guest/gltest.dol, which reads back what was drawn in every way a game can.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -DGEKKO -mogc -mcpu=750 -meabi -mhard-float -I$DEVKITPRO/libogc/include gltest/main.c -L$DEVKITPRO/libogc/lib/cube -logc -lm -o /tmp/t.elf
elf2dol /tmp/t.elf gltest.dol'
