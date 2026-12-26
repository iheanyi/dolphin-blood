#!/bin/sh
# Builds the guest DOLs with devkitPPC in Docker. Usage: guest/build.sh
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
powerpc-eabi-gcc -O2 -mcpu=750 -meabi -mhard-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -ffp-contract=fast -nostdlib -Wl,-Ttext-segment=0x80004000,-Tbench.ld bench.c -lgcc -o bench.elf
elf2dol bench.elf bench.dol
ex=$DEVKITPRO/examples/gamecube
for p in templates/application:hello graphics/fb/pageflip:pageflip graphics/fb/consoletest:consoletest; do
  d=/tmp/${p#*:}; cp -r $ex/${p%:*} $d; make -C $d >/dev/null; cp $d/*.dol /g/${p#*:}.dol
done'
python3 pad.py bench.dol
ls -la *.dol
