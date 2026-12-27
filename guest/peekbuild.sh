#!/bin/sh
# Builds guest/peektest.dol.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -DGEKKO -mogc -mcpu=750 -meabi -mhard-float -I$DEVKITPRO/libogc/include peektest.c -L$DEVKITPRO/libogc/lib/cube -logc -lm -o /tmp/d.elf
elf2dol /tmp/d.elf peektest.dol'
