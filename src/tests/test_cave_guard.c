/* Another mod's writes over our text tail caves, before and after our own (cave_guard.h), on a simulated image that
   holds every patch line's original bytes. The cheat ranges are the 01.003.001 CheatRunner file's (port/caves.map). */
#include <assert.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "colorfilter.h"
#include "patches.h"
#pragma GCC diagnostic pop

#define N (int)(sizeof GROUPS / sizeof GROUPS[0])
enum { S_ORIG, S_DONE, S_MIXED, S_FAIL };
static uint8_t *image;
static uint64_t g_base;
static int g_on[48], stopped, stops, notes;
static char last_note[512], last_log[512];
static void lg(const char *f, ...) { va_list a; va_start(a, f); vsnprintf(last_log, sizeof last_log, f, a); va_end(a); }
static void notify(const char *f, ...) { va_list a; va_start(a, f); vsnprintf(last_note, sizeof last_note, f, a); va_end(a); notes++; }
static int hexb(const char *h, uint8_t *o, int max) {
    int n = 0; unsigned v;
    while (h[0] && h[1] && n < max && sscanf(h, "%2x", &v) == 1) { o[n++] = (uint8_t)v; h += 2; }
    return n;
}
static int group_state(uint64_t base, const struct pgroup *g) {
    int orig = 0, done = 0;
    (void)base;
    for (int i = 0; i < g->n; i++) {
        uint8_t o[2048], w[2048];
        hexb(g->l[i].orig, o, sizeof o); hexb(g->l[i].new_, w, sizeof w);
        if (!memcmp(image + g->l[i].rva, o, g->l[i].n)) orig++;
        else if (!memcmp(image + g->l[i].rva, w, g->l[i].n)) done++;
    }
    return orig == g->n ? S_ORIG : done == g->n ? S_DONE : S_MIXED;
}
static void line_put(const struct pline *l, int on) { hexb(on ? l->new_ : l->orig, image + l->rva, (int)l->n); }
static int lines_write(const struct pline *l, int n, int on) {
    assert(stopped);
    for (int i = 0; i < n; i++) line_put(&l[i], on);
    return 0;
}
static int game_stop(void) { stopped = 1; stops++; return 0; }
static void game_cont(void) { stopped = 0; }
#include "cave_guard.h"

static int find(const char *name) {
    for (int i = 0; i < N; i++) if (!strcmp(GROUPS[i].name, name)) return i;
    abort();
}
static void fresh(void) {
    for (int i = 0; i < N; i++) for (int k = 0; k < GROUPS[i].n; k++) line_put(&GROUPS[i].l[k], 0);
    memset(g_on, 0, sizeof g_on);
    memset(image + TEXT_TAIL_LO, 0, TEXT_TAIL_HI - TEXT_TAIL_LO);
    stops = notes = 0; g_guard_told = 0;
}
static void put(int gi) { g_on[gi] = 1; for (int k = 0; k < GROUPS[gi].n; k++) line_put(&GROUPS[gi].l[k], 1); }

int main(void) {
    assert((image = calloc(1, 0xE840000)));
    /* No own bytes in the ranges the cheats write, except First person: the same cave and the same patch there. */
    static const uint32_t cheat[][2] = { {0x8EC9380, 0x8EC9444}, {0x8EC9580, 0x8EC9FE7}, {0x8ECA800, 0x8ECA950},
                                         {0x8ECB000, 0x8ECB787}, {0x8ECBE40, 0x8ECBEED}, {0x8EC92E0, 0x8EC937C} };
    int first = find("First person"), guarded = 0;
    for (int i = 0; i < N; i++) for (int k = 0; k < GROUPS[i].n; k++) {
        const struct pline *l = &GROUPS[i].l[k];
        for (size_t c = 0; c < sizeof cheat / sizeof *cheat; c++)
            assert(i == first || l->rva >= cheat[c][1] || l->rva + l->n <= cheat[c][0]);
        guarded += site_to_tail(l);
    }
    assert(guarded >= 15);

    int bloom = find("No Bloom");
    const struct pline *cave = &GROUPS[bloom].l[0], *site = &GROUPS[bloom].l[1];
    assert(in_tail(cave->rva) && site_to_tail(site) && !site_to_tail(cave));
    fresh();                                              /* the cheat first: left out, named once */
    assert(!cave_foreign(0, &GROUPS[bloom]));
    image[cave->rva + 7] = 0xCC;
    assert(cave_foreign(0, &GROUPS[bloom]) == cave->rva);
    taken_note("No Bloom"); taken_note("120 Hz"); taken_tell(); taken_tell();
    assert(notes == 1 && strstr(last_note, "No Bloom, 120 Hz: off this game"));

    fresh(); put(bloom); guard_tick();                    /* ours intact: nothing */
    assert(!stops && !notes && line_group_state(0, site) == S_DONE);
    image[cave->rva + 7] ^= 0xFF; guard_tick(); guard_tick();   /* the cheat after us: hook out, told once */
    assert(stops == 1 && notes == 1 && !stopped && line_group_state(0, site) == S_ORIG && !g_on[bloom]);
    fresh(); put(bloom); memset(image + cave->rva, 0, cave->n); guard_tick();   /* the cheat switched off again: zeros */
    assert(line_group_state(0, site) == S_ORIG && notes == 1);
    fresh(); put(bloom); line_put(site, 0); image[cave->rva] ^= 0xFF; guard_tick();   /* a row had it off: no notice */
    assert(!stops && !notes);

    for (int i = 0; i < N; i++) {                         /* every guarded group lets go of all its tail hooks */
        int sites = 0;
        for (int k = 0; k < GROUPS[i].n; k++) sites += site_to_tail(&GROUPS[i].l[k]);
        if (!sites) continue;
        fresh(); put(i);
        for (int k = 0; k < GROUPS[i].n; k++) if (in_tail(GROUPS[i].l[k].rva)) { image[GROUPS[i].l[k].rva] ^= 0xFF; break; }
        guard_tick();
        assert(notes == 1);
        for (int k = 0; k < GROUPS[i].n; k++)
            assert(!site_to_tail(&GROUPS[i].l[k]) || line_group_state(0, &GROUPS[i].l[k]) == S_ORIG);
        printf("  %s: %d hook(s) taken out\n", GROUPS[i].name, sites);
    }
    puts("Cave guard tests passed");
    return 0;
}
