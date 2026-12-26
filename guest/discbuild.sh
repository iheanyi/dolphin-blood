#!/bin/sh
# Builds guest/disctest.iso, a bootable disc image that tests the disc drive.
set -e
cd "$(dirname "$0")"
docker run --rm -v "$PWD":/g -w /g devkitpro/devkitppc bash -ec '
export PATH=$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH
F="-O2 -mcpu=750 -meabi -msoft-float -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib"
printf "SECTIONS { . = 0x81200000; .t : { *(.start) *(.text*) *(.rodata*) *(.data*) *(.sdata*) *(.sbss*) *(.bss*) } _SDA_BASE_ = 0x81208000; _SDA2_BASE_ = 0x81208000; /DISCARD/ : { *(.eh_frame*) *(.comment) *(.gnu.attributes) } }" > /tmp/a.ld
powerpc-eabi-gcc $F -msdata=none -T/tmp/a.ld apploader.c -lgcc -o /tmp/a.elf
powerpc-eabi-objcopy -O binary --set-section-flags .t=alloc,load,contents /tmp/a.elf /g/apploader.bin
powerpc-eabi-gcc $F -Wl,-Ttext-segment=0x80004000,-Tbench.ld disctest.c -lgcc -o /tmp/t.elf
elf2dol /tmp/t.elf disctest.dol'
python3 pad.py disctest.dol
python3 mkdisc.py apploader.bin disctest.dol disctest.iso
ls -l disctest.iso
