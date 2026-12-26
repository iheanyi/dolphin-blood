ENTRY(_start)
SECTIONS {
  . = 0x80004000;
  .init : { *(.init) }
  .text : { *(.text*) }
  .rodata : ALIGN(32) { *(.rodata*) }
  .sdata2 : { _SDA2_BASE_ = . + 0x8000; *(.sdata2*) *(.sbss2*) }
  .data : ALIGN(32) { *(.data*) }
  .sdata : { _SDA_BASE_ = . + 0x8000; *(.sdata*) }
  .sbss : { *(.sbss*) }
  .bss : ALIGN(32) { *(.bss*) *(COMMON) }
  /DISCARD/ : { *(.comment) *(.gnu.attributes) *(.eh_frame*) }
}
