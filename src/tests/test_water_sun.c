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
static int g_on[1], notes, nears, writes;
static int64_t clk = 100000;
static uint64_t trail[4];
static char last_note[256];
static uint8_t gpu[2][0x100000];               /* one mapped piece in each range */
static const uint64_t AT[2] = { 0x1068400000ull, 0x10A0000000ull };
static uint8_t *mem(uint64_t a, size_t n) {
    for (int i = 0; i < 2; i++) if (a >= AT[i] && a + n <= AT[i] + sizeof gpu[i]) return gpu[i] + (a - AT[i]);
    return NULL;
}
static uint64_t hole;                          /* the start of a 16 KB page that is not mapped */
/* As vipatch.c's: piece by piece, and what came before a missing page is already copied when it fails. */
static int phys_rw(uint64_t a, void *b, size_t n, int wr) {
    uint8_t *p = b;
    for (size_t c; n; a += c, p += c, n -= c) {
        c = 0x4000 - (size_t)(a & 0x3FFF);
        if (c > n) c = n;
        uint8_t *m = hole && (a & ~0x3FFFull) == hole ? NULL : mem(a, c);
        if (!m) return -1;
        if (!wr) { memcpy(p, m, c); continue; }
        assert(n == 4);
        memcpy(m, p, c); trail[writes++ & 3] = a;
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
    writes = 0; assert(!wsr_set(0) && !wsr_get() && !g_ws_n && writes == 10);     /* off: the game's bytes again */
    assert(trail[1] == trail[0] + 4);                                           /* first half first */
    for (int k = 1; k < 4; k++) assert(!memcmp(mem(at[k], 32), g_ws_sig[k], 32));

    memset(gpu, 0, sizeof gpu); nears = notes = writes = 0;                     /* another build: other registers */
    for (int k = 0; k < 4; k++) { plant(k, at[k]); *mem(at[k] + 8, 1) ^= 1; }
    assert(!wsr_set(1)); run(1200000);
    assert(!writes && !g_ws_done && nears >= 4 && notes == 1 && strstr(last_note, "nothing was changed"));
    puts("Water sun fix checks passed");
    return 0;
}
