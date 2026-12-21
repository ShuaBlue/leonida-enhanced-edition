#ifndef LEONIDA_GAME_BUILD_H
#define LEONIDA_GAME_BUILD_H

#include <stdint.h>
#include <string.h>

#define GAME_VERSION "01.003.001"
/* Shared by game text objects, including station names and ATM prompts.
   This is the class RVA. The old 0xA7B7D20 was an absolute address. */
#define GAME_TEXT_VTABLE 0xA313E10u

/* GTA VI title IDs the code check is run on. Tested on PPSA38500. PPSA01547 (EU and worldwide) and PPSA29660 (Japan)
   are reported to run the same 01.003.001 program: they are taken only when every window below matches exactly, so
   any other program is refused as another build is. */
static const char *const game_titles[] = { "PPSA38500", "PPSA01547", "PPSA29660" };
static int game_title_known(const char *tid) {
    for (size_t i = 0; i < sizeof game_titles / sizeof game_titles[0]; i++)
        if (!strcmp(tid, game_titles[i])) return 1;
    return 0;
}

/* PPSA38500 has the same title ID on both builds. These unpatched text
   windows are at the entry path, weather update and profile update. Their
   relative operands are stable across load bases. Never use a patch site
   here: restarting Leonida must identify an already patched game too. */
static const struct {
    uint32_t rva;
    uint8_t bytes[16];
} game_signatures[] = {
    {0x421AF88, {0xe8, 0x53, 0xb5, 0xca, 0x04, 0xe8, 0x7e, 0x50, 0xde, 0xfb, 0x44, 0x89, 0xf7, 0x4c, 0x89, 0xfe}},
    {0x14CA532, {0x80, 0x3d, 0xe7, 0xb8, 0x1e, 0x0d, 0x00, 0x75, 0x16, 0x80, 0x3d, 0x70, 0xa8, 0x1a, 0x0d, 0x00}},
    {0x5D32E7A, {0x48, 0x8b, 0x05, 0xaf, 0xfc, 0x54, 0x06, 0x48, 0x85, 0xc0, 0x0f, 0x84, 0x35, 0x0a, 0x00, 0x00}},
};

enum game_build { GAME_UNREADABLE, GAME_MISMATCH, GAME_MATCH };

static enum game_build game_build_check(uint64_t base, int (*read_bytes)(uint64_t, void *, size_t)) {
    uint8_t buf[sizeof game_signatures[0].bytes];
    if (!base) return GAME_UNREADABLE;
    for (size_t i = 0; i < sizeof game_signatures / sizeof game_signatures[0]; i++) {
        if (read_bytes(base + game_signatures[i].rva, buf, sizeof buf)) return GAME_UNREADABLE;
        size_t z = 0;
        while (z < sizeof buf && !buf[z]) z++;
        if (z == sizeof buf) return GAME_UNREADABLE;   /* a page not filled in yet: try again, never a verdict */
        if (memcmp(buf, game_signatures[i].bytes, sizeof buf)) return GAME_MISMATCH;
    }
    return GAME_MATCH;
}
#endif
