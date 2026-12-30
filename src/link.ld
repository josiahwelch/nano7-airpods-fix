ENTRY(payload_entry)
SECTIONS {
  . = 0;
  .text : { *(.text*) *(.rodata*) }
  .data ALIGN(4) : { *(.data*) }
  .bss ALIGN(16) (NOLOAD) : { *(.bss*) *(COMMON) }
  /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
