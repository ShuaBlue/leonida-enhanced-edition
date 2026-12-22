/* The game's text lookup site. It is one of the LEONIDA tab's lines, a jump to the tab's names code, except while the
   radio borrows it: for the one-shot name capture or the wheel icon's hook. Included by vipatch.c. */
#ifndef LEONIDA_NAMES_SITE_H
#define LEONIDA_NAMES_SITE_H

#define NAMES_CODE  0xE818800u     /* own memory block, a line of g_names */
#define CAP_CAVE    0xE802300u     /* own memory block */
#define CAP_SITE    0x1E19C40u
#define RI_ICONHOOK 0x8ECAE70u     /* stays in the eboot cave: moved to the own block, the game closed when the wheel was scrolled (console 2026-12-02); it starts a game thread (icon_worker) */
static const uint8_t CAP_SITE_PAY[8] = { 0xe9, 0xbb, 0xeb, 0x9f, 0x0c, 0x90, 0x90, 0x90 };   /* payload names jump */
static const uint8_t CAP_SITE_NEW[8] = { 0xe9, 0xbb, 0x86, 0x9e, 0x0c, 0x90, 0x90, 0x90 };   /* site -> CAP_CAVE */
static const uint8_t CAP_SITE_ICON[8] = { 0xe9, 0x2b, 0x12, 0x0b, 0x07, 0x90, 0x90, 0x90 };  /* site -> RI_ICONHOOK */

/* Site back to the names jump, only when this build's names code is there to jump to. In a game that an older Leonida
   patched it is not (2.0.0 has it at 0x8ECB880): the borrowed jump then stays, it still leads to that version's code. */
static int names_site_back(uint64_t base) {
    for (size_t i = 0; i < sizeof g_names / sizeof g_names[0]; i++) {
        uint8_t want[128], cur[128];
        const struct pline *l = &g_names[i];
        if (l->rva != NAMES_CODE) continue;
        if (l->n > sizeof want || hexb(l->new_, want, sizeof want) != (int)l->n || phys_rw(base + l->rva, cur, l->n, 0) ||
            memcmp(cur, want, l->n)) return -1;
        return phys_rw(base + CAP_SITE, (void *)(uintptr_t)CAP_SITE_PAY, 8, 1);
    }
    return -1;
}
/* A payload killed while the radio had the site (restart, Payload Manager) leaves the borrowed jump in the game: the
   tab then read as "not originals" (60 s wait, tab skipped) and the radio found the site taken (no name capture, The
   Vault icon; console test 1, 2026-12-17). The run that borrowed it is gone, so the site goes back to the names jump
   before anything is checked. Only these two exact jumps are touched; the caves they point to stay as they are. */
static void names_site_reset(uint64_t base) {
    uint8_t site[8];
    if (phys_rw(base + CAP_SITE, site, 8, 0)) { lg("Radio: text lookup site %x not readable: not checked for an earlier run's jump", CAP_SITE); return; }
    const char *what = !memcmp(site, CAP_SITE_NEW, 8) ? "name capture" : !memcmp(site, CAP_SITE_ICON, 8) ? "icon hook" : NULL;
    if (!what) return;
    if (!names_site_back(base)) { lg("Radio: an earlier run's %s was still on the text lookup site: back to the names jump", what); return; }
    lg("Radio: the %s of another Leonida version is on the text lookup site: left there", what);
    notify("Another Leonida version is still in this game. Restart GTA VI to use this one.");
}
#endif
