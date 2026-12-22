IC      = 0xE6E2E50;
NAMES   = 0xE818800;
FACTORY = 0x8E418B0;
GETTEX  = 0x8E51250;
ENTRY(icon_hook)
SECTIONS {
  /* See src/port/caves.map for the icon reservation. */
  . = 0x8ECAE70;
  .text : { *(.text.0hook) *(.text*) }
  ASSERT(. <= 0x8ECAFE0, "icon hook too big")
  . = 0xE6E2E80;
  .rodata : { *(.rodata*) *(.data*) *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.rodata) == 0, "no constants in memory")
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
