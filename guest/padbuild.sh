#!/bin/sh
# Builds guest/padtest.dol, which shows what the controllers report.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -DGEKKO -mogc -mcpu=750 -meabi -mhard-float -I$DEVKITPRO/libogc/include padtest/main.c -L$DEVKITPRO/libogc/lib/cube -logc -lm -o /tmp/t.elf
elf2dol /tmp/t.elf padtest.dol'
