/* PPSA38500 01.003.001, payload gyro */
PAD0   = 0xDF7FCB0;
GSTATE = 0xE800900;   /* payload own memory block (OWN_RVA 0xE800000, vipatch.c) */
RADIO  = 0xDC08A10;
FCST   = 0xE6E3E00;
BACK   = 0x8389FC9;
GPDIR  = 0xAD0FD40;
VT_TP  = 0xA23B218;
VT_FP  = 0xA23AFB0;
ENTRY(gyro_entry)
SECTIONS {
  /* Payload reservations in src/port/caves.map */
  . = 0xE800000;
  .text : { stub.o(.text) *(.text) }
  ASSERT(. <= 0xE800600, "gyro text too big (0xE800600 = .text2)")
  . = 0xE800600;
  .text2 : { *(.text2) }
  ASSERT(. <= 0xE800800, "gyro text2 too big (0xE800800 = constants)")
  . = 0xE800800;
  .rodata : { *(.rodata*) *(.data*) *(.bss*) *(COMMON) }
  ASSERT(. <= 0xE800900, "gyro constants too big (0xE800900 = GSTATE)")
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
