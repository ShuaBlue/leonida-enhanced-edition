/* PPSA38500 01.003.001, No clothing (undress.c) */
lock = 0x1040;             unlock = 0xFF0;
outfit_of = 0x3218F0;      request_new = 0x277D8F0;   request_free = 0x32DFEE0;
capture = 0x32E0600;       item_add = 0x5B2C930;      item_remove = 0x5B2C820;
capture_item = 0x5B2CC20;  commit = 0x5B3F720;        slot_has = 0x1798E40;
dress = 0x7C1B480;         dress_copy = 0x44A22E0;    drop_request = 0x7C19CB0;
handle_copy = 0x38AEF0;    nothing = 0x2A10;
PLAYER = 0xDBF8000;        PEDS = 0xDC092B0;          UI_FLAGS = 0xAD0E3DC;
OUTFIT_LOCK = 0xB054400;   REQ_COUNT = 0xB061E1C;     REQS = 0xB061E20;
CATEGORIES = 0xE47C2F8;    CATEGORY_COUNT = 0xE47C300;
RECORDS = 0xB069ED0;       RECORD_COUNT = 0xB069ED8;
ITEMS = 0xE47C1C0;         item_of = 0x3C6A30;
PAD_BACK = 0x8386FE6;      DRESS_GO = 0x5B2F35F;      DRESS_NOT = 0x5B2F40B;
S = 0xE813000;
ENTRY(pad_entry)
SECTIONS {
  /* Payload reservations in src/port/caves.map */
  . = 0xE814000;
  .text : { stub.o(.text) *(.text*) }
  ASSERT(. <= 0xE816000, "undress code too big for its range in caves.map")
  .rodata : { *(.rodata*) *(.data*) *(.bss*) *(COMMON) }
  ASSERT(SIZEOF(.rodata) == 0, "undress: constants would not be in the patch")
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
