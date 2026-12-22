/* The water shader search and its writes on simulated GPU memory. */
#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int hexb(const char *h, uint8_t *o, int max) {
    int n = 0; unsigned v;
    while (h[0] && h[1] && n < max && sscanf(h, "%2x", &v) == 1) { o[n++] = (uint8_t)v; h += 2; }
    return n;
}
static uint64_t g_base = 0x400000;
static uint32_t mark;                          /* the own block word */
static int g_on[1], g_own = 1, notes, nears, writes;
static int64_t clk = 100000;
static uint64_t trail[4];
static char last_note[256];
static uint8_t gpu[2][0x100000];               /* one mapped piece in each range */
static const uint64_t AT[2] = { 0x1068400000ull, 0x10A0000000ull };
static uint8_t *mem(uint64_t a, size_t n) {
    if (a == g_base + 0xE818640) return (uint8_t *)&mark;
    for (int i = 0; i < 2; i++) if (a >= AT[i] && a + n <= AT[i] + sizeof gpu[i]) return gpu[i] + (a - AT[i]);
    return NULL;
}
static int g_pid = 1, gone, gone_after = -1;    /* the game closes at the nth look */
static int own_gone(int pid) { (void)pid; if (gone_after >= 0 && !gone_after--) gone = 1; return gone; }
static uint64_t hole;                          /* the start of a 16 KB page that is not mapped */
/* As vipatch.c's: piece by piece, and what came before a missing page is already copied when it fails. */
static int phys_rw(uint64_t a, void *b, size_t n, int wr) {
    uint8_t *p = b;
    assert(!gone);                                /* nothing through a closed game's page tables */
    for (size_t c; n; a += c, p += c, n -= c) {
        c = 0x4000 - (size_t)(a & 0x3FFF);
        if (c > n) c = n;
        uint8_t *m = hole && (a & ~0x3FFFull) == hole ? NULL : mem(a, c);
        if (!m) return -1;
        if (!wr) { memcpy(p, m, c); continue; }
        assert(n == 4);
        memcpy(m, p, c);
        if (m != (uint8_t *)&mark) trail[writes++ & 3] = a;
    }
    return 0;
}
static int cfg_index(const char *k) { return strcmp(k, "Water sun fix") ? -1 : 0; }
static int64_t now_ms(void) { static int n; if (++n % 64 == 0) clk++; return clk; }
static int64_t gta_age_ms(void) { return clk; }
static void lg(const char *f, ...) { nears += strstr(f, "like a water shader") != NULL; }
static void notify(const char *f, ...) { va_list a; va_start(a, f); vsnprintf(last_note, sizeof last_note, f, a); va_end(a); notes++; }
#include "water_sun.h"

static void plant(int k, uint64_t at) { memcpy(mem(at, 32), g_ws_sig[k], 32); }
static void run(int64_t ms) { for (int64_t end = clk + ms; clk < end; clk += 50) ws_tick(); }
static int patched(void) {                      /* our bytes anywhere in the GPU memory */
    int n = 0;
    for (int i = 0; i < 2; i++) for (uint32_t o = 0; o + 8 <= sizeof gpu[i]; o += 4)
        for (int k = 0; k < WS_N; k++) n += ws_form(k, gpu[i] + o) > 0;
    return n;
}
static int count(int on) { int n = 0; for (int i = 0; i < g_ws_n; i++) n += ws_state(g_ws_site[i].k, g_ws_site[i].at) == on; return n; }
int main(void) {
    ws_reset();
    static const uint64_t at[4] = { 0x1068400010ull, 0x1068440000ull - 12, 0x1068480040ull, 0x10A0050000ull };   /* one across two chunks */
    hole = AT[0] + 0x8000;                                                      /* between shader 0 and 1, in the same chunk */
    run(60000); assert(!writes && !g_ws_n);                                     /* off: not even a search */
    for (int k = 0; k < 3; k++) plant(k, at[k]);
    g_on[0] = 1; run(60000);
    assert(!writes && !notes);                                                  /* three of four: nothing written */
    plant(3, at[3]); plant(3, at[3] + 0x100);
    run(120000);
    assert(g_ws_done && g_ws_n == 5 && count(1) == 5 && notes == 1 && writes == 10);
    assert(trail[0] == trail[1] + 4 && trail[2] == trail[3] + 4);               /* second half first */
    memcpy(mem(at[2] + 16, 8), g_ws_sig[2] + 16, 8);                            /* the game loaded one again */
    run(20000); assert(count(1) == 5 && writes == 12);
    memset(mem(at[0], 32), 0, 32); plant(0, at[0] + 0x400);                     /* and one somewhere else */
    run(120000); assert(g_ws_done && count(1) == 5 && notes == 1);
    assert(mark == 1);
    writes = 0; assert(!wsr_set(0) && !wsr_get()); run(50);
    assert(!g_ws_n && writes == 10);                                            /* off: the known ones at once */
    assert(trail[1] == trail[0] + 4);                                           /* first half first */
    for (int k = 1; k < 4; k++) assert(!memcmp(mem(at[k], 32), g_ws_sig[k], 32));
    run(120000); assert(!mark && !patched() && writes == 10);                   /* and one whole search before it is done */

    wsr_set(1); run(120000); assert(count(1) == 5);                             /* off while the search for a moved one runs */
    uint8_t was[32]; memcpy(was, mem(at[1], 32), 32);
    memset(mem(at[1], 32), 0, 32); memcpy(mem(at[3] + 0x40000, 32), was, 32);
    g_ws_next = 0; while (g_ws_done) ws_tick();
    g_ws_next = 0; while (__builtin_popcount((unsigned)g_ws_seen) < 3) ws_tick();
    wsr_set(0); run(50); assert(patched());
    run(120000); assert(!mark && !patched());

    wsr_set(1); run(120000); assert(patched() == 5);                            /* a payload restart, with the row off */
    ws_reset(); g_on[0] = 0; run(120000); assert(!mark && !patched());
    writes = 0; run(1200000); assert(!writes && !g_ws_at);                      /* clean: no more searching */

    wsr_set(1); run(120000);                                                    /* stopped between the two writes */
    memcpy(mem(at[2] + 16, 4), g_ws_sig[2] + 16, 4); assert(ws_state(2, at[2] + 16) == 2);
    run(20000); assert(count(1) == 5);
    memcpy(mem(at[2] + 16, 4), g_ws_sig[2] + 16, 4); wsr_set(0); run(120000); assert(!mark && !patched());

    memset(gpu, 0, sizeof gpu); for (int i = 0; i < 40; i++) plant(i & 3, at[3] + 0x40 * (uint64_t)i);   /* more than the list holds */
    plant(0, at[0]); plant(1, at[1]); plant(2, at[2]);
    wsr_set(1); run(120000); assert(count(1) == 32 && g_ws_more == 11);
    wsr_set(0); run(120000); assert(!patched());

    /* The game closes at any point of a search or a write: nothing is read or written after that. */
    for (int n = 0; n < 12000; n += n < 40 ? 1 : 997) {
        memset(gpu, 0, sizeof gpu); mark = 0; gone = 0; gone_after = -1; ws_reset();
        for (int k = 0; k < 4; k++) plant(k, at[k]);
        g_on[0] = 1; gone_after = n;
        for (int i = 0; i < 100000 && !gone && !g_ws_done; i++) { clk += 50; ws_tick(); }
        assert(gone || g_ws_done);
    }
    gone_after = -1; gone = 0; ws_reset();
    for (int n = 0; n < 12; n++) {                                              /* and during the writes themselves */
        gone = 0; gone_after = -1; run(120000); assert(g_ws_done);
        gone_after = n; ws_all(0); gone = 0; gone_after = -1; ws_all(1);
    }
    /* The own block: asked for when the fix is on, or when an earlier run left its mark. */
    g_on[0] = 1; mark = 0; assert(ws_needs_block(g_base));
    g_on[0] = 0; assert(!ws_needs_block(g_base));
    mark = 1; assert(ws_needs_block(g_base));
    wsr_set(1); run(120000); wsr_set(0); run(120000); assert(!mark && !patched());

    memset(gpu, 0, sizeof gpu); nears = notes = writes = 0;                     /* another build: other registers */
    for (int k = 0; k < 4; k++) { plant(k, at[k]); *mem(at[k] + 8, 1) ^= 1; }
    assert(!wsr_set(1)); run(1200000);
    assert(!writes && !g_ws_done && nears >= 4 && notes == 1 && strstr(last_note, "nothing was changed"));
    puts("Water sun fix checks passed");
    return 0;
}
