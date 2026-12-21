RIST = 0xE6E2E00;
AUDG = 0xE6D7F80;
OUTG = 0xDC5F198;
GENF = 0x5CC5E0;
RIBM = 0xE802C00;
RIOW = 0xE802C80;
ENTRY(ri_gen)
SECTIONS {
  /* the payload's own memory block (src/port/caves.map zone "own") */
  . = 0xE802600;
  .text : { *(.text*) }
  ASSERT(. <= 0xE802C00, "radio inject cave too big (0xE802C00 = station bitmap RIBM)")
  . = 0xE6E2E80;
  .rodata : { *(.rodata*) *(.data*) *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.rodata) == 0, "no constants in memory: code pages are execute-only")
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
