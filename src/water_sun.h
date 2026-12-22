/* Water sun fix: the sun path on water dims when clouds cover the sun. Port of Diner0l's GTA6-Water-Sun-Fix 1.0.0
   (github.com/Diner0l/GTA6-Water-Sun-Fix, GPL-3.0-or-later): its four shader sites, its write order and its checks.
   The water lighting shaders (PS_ResolveDeferred_0..3) get two values per pixel in neighbouring registers: the sun's
   shadow, which scales the highlight, and how much of the sun the clouds leave. The game uses the second only to widen
   the highlight. In each shader one 8-byte instruction is written in its 4-byte form, and the 4 bytes that frees hold
   shadow = shadow * cloud. Under a clear sky cloud is 1 and nothing changes.
   The shaders are game data in the GPU's memory, not in the executable, so they are found by their bytes: only the exact
   32 bytes below are ever written to, and nothing is written until all four are found. A shader that has the same
   instructions with other registers (another game build) goes to the log and is left alone.
   Included by vipatch.c. The search runs in slices in game_loop's 50 ms rounds. */
#ifndef LEONIDA_WATER_SUN_H
#define LEONIDA_WATER_SUN_H

#define WS_N      4
#define WS_CHUNK  0x40000u
#define WS_PAGE   0x4000u          /* the game's smallest mapping */
#define WS_SLICE  15               /* ms of searching per round */
#define WS_START  30000            /* ms after the game's start: the shaders are loaded by then */
#define WS_CHECK  15000            /* ms between two looks at the patched sites */
#define WS_TELL   6                /* full searches without a result before the player is told */
/* 16 bytes before the site, the site (8), 8 after; the site's new bytes */
static const struct { const char *sig, *fixed; } WS_DEF[WS_N] = {
    {"6a068686030041d51207ae012404eabef900397c030006861e0088bf3f070806", "112522108006327c"},
    {"6a068686000041d52101ae010c04eabef900397c000006861e0088bf23010206", "204340108000327c"},
    {"6a068686050041d50f0bae013204eabef900397c050006861e0088bf0d0b0c06", "0e1f1c10800a327c"},
    {"6a068686000041d51101ae010604eabef900397c000006861e0088bf20010206", "102320108000327c"},
};
/* where the game's GPU heaps are: the part the shaders were found in first, then all of it */
static const uint64_t WS_RANGE[2][2] = { {0x1068000000ull, 0x1076000000ull}, {0x1060000000ull, 0x10F4C00000ull} };
#define WS_MARK 0xE818640u               /* u32 in the own block: 1 from before the first write of this game until a whole search
                                          finds every shader with the game's bytes, so a payload restart knows too */
static uint8_t g_ws_sig[WS_N][32], g_ws_new[WS_N][8];
static struct { int k; uint64_t at; } g_ws_site[32];
static int g_ws_n, g_ws_more, g_ws_range, g_ws_tries, g_ws_seen, g_ws_near, g_ws_done;
static int g_ws_on, g_ws_mark;         /* the setting at the last tick; WS_MARK, -1 = not read yet */
static int g_ws_back, g_ws_bad;        /* this search with the fix off: shaders put back, not put back */
static int g_ws_told;                   /* bit 0: not in this game, bit 1: on */
static uint64_t g_ws_at;               /* where the search goes on, 0 = start a new one */
static int64_t g_ws_next, g_ws_t0;
static void ws_reset(void) {
    for (int k = 0; k < WS_N; k++) { hexb(WS_DEF[k].sig, g_ws_sig[k], 32); hexb(WS_DEF[k].fixed, g_ws_new[k], 8); }
    g_ws_n = g_ws_range = g_ws_tries = g_ws_seen = g_ws_near = g_ws_done = g_ws_told = g_ws_on = 0;
    g_ws_mark = -1;
    g_ws_at = 0; g_ws_next = 0;
}
/* A site's 8 bytes: 0 = the game's, 1 = ours, 2 = halfway between the two writes of ws_set, -1 = anything else */
static int ws_form(int k, const uint8_t *b) {
    const uint8_t *orig = g_ws_sig[k] + 16, *fixed = g_ws_new[k];
    if (!memcmp(b, fixed, 8)) return 1;
    if (memcmp(b, orig, 4)) return -1;
    return !memcmp(b + 4, orig + 4, 4) ? 0 : !memcmp(b + 4, fixed + 4, 4) ? 2 : -1;
}
static int ws_state(int k, uint64_t at) {
    uint8_t b[8] = {0};
    return own_gone(g_pid) || phys_rw(at, b, sizeof b, 0) ? -1 : ws_form(k, b);
}
static int ws_mark(uint32_t v) {
    uint32_t c = !v;
    if (own_gone(g_pid) || phys_rw(g_base + WS_MARK, &v, 4, 1) || phys_rw(g_base + WS_MARK, &c, 4, 0) || c != v) return -1;
    g_ws_mark = (int)v;
    return 0;
}
static int ws_put(uint64_t at, const uint8_t *v) {
    uint8_t c[4] = {0};
    return own_gone(g_pid) || phys_rw(at, (void *)(uintptr_t)v, 4, 1) || phys_rw(at, c, 4, 0) || memcmp(c, v, 4) ? -1 : 0;
}
/* Memory at va, zeros where a page is not mapped. */
static void ws_read(uint64_t va, uint8_t *buf, size_t len) {
    if (!phys_rw(va, buf, len, 0)) return;
    for (size_t o = 0, c; o < len; o += c) {
        c = len - o < WS_PAGE ? len - o : WS_PAGE;
        if (phys_rw(va + o, buf + o, c, 0)) memset(buf + o, 0, c);
    }
}
/* The GPU can run the shader between the two writes. Second half first on the way in, last on the way out: the other
   order would leave a scalar instruction there that overwrites the shader's saved exec mask. */
static int ws_set(int k, uint64_t at, int on) {
    int st = ws_state(k, at);
    const uint8_t *orig = g_ws_sig[k] + 16, *fixed = g_ws_new[k];
    if (st < 0) return -1;
    if (st == on) return 0;
    return on ? ws_put(at + 4, fixed + 4) || ws_put(at, fixed) : ws_put(at, orig) || ws_put(at + 4, orig + 4);
}
static int ws_all(int on) {               /* every site found: 0 = all in the wanted state */
    int bad = 0;
    for (int i = 0; i < g_ws_n; i++) bad |= ws_set(g_ws_site[i].k, g_ws_site[i].at, on);
    return bad ? -1 : 0;
}
/* the same instructions with any registers: the shader of another build */
static int ws_near(const uint8_t *b) {
    return !memcmp(b, g_ws_sig[0], 4) && !memcmp(b + 5, g_ws_sig[0] + 5, 3) && !memcmp(b + 10, g_ws_sig[0] + 10, 2) &&
           !memcmp(b + 13, g_ws_sig[0] + 13, 7) && !memcmp(b + 21, g_ws_sig[0] + 21, 3) && !memcmp(b + 26, g_ws_sig[0] + 26, 2);
}
static void ws_look(const uint8_t *buf, uint64_t base) {      /* one chunk plus the 32 bytes after it */
    for (uint32_t o = 0; o < WS_CHUNK; o += 4) {
        const uint8_t *b = buf + o;
        if (b[0] != 0x6a || b[1] != 0x06 || b[2] != 0x86 || b[3] != 0x86) continue;
        int k = 0;
        for (; k < WS_N; k++)
            if (!memcmp(b, g_ws_sig[k], 16) && !memcmp(b + 24, g_ws_sig[k] + 24, 8) && ws_form(k, b + 16) >= 0) break;
        uint64_t at = base + o + 16;
        if (k < WS_N) {
            int st = ws_state(k, at);
            if (st < 0) continue;
            if (!g_ws_on) {
                if (st && ws_set(k, at, 0)) g_ws_bad++; else g_ws_back += st != 0;
                continue;
            }
            if (g_ws_n == (int)(sizeof g_ws_site / sizeof *g_ws_site)) { g_ws_more++; continue; }
            g_ws_site[g_ws_n].k = k; g_ws_site[g_ws_n++].at = at;
            g_ws_seen |= 1 << k;
            lg("Water sun fix: shader %d at %llx", k, (unsigned long long)at);
        } else if (g_ws_on && ws_near(b) && g_ws_near < 8) {
            char hex[65];
            for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", b[i]);
            g_ws_near++;
            lg("Water sun fix: like a water shader, but not one it knows, at %llx: %s", (unsigned long long)at, hex);
        }
    }
}
static int ws_search(void) {              /* 1 = a whole search is finished */
    static uint8_t buf[WS_CHUNK + 32];
    int64_t t0 = now_ms();
    if (!g_ws_at) { g_ws_n = g_ws_more = g_ws_seen = g_ws_range = g_ws_back = g_ws_bad = 0; g_ws_at = WS_RANGE[0][0]; g_ws_t0 = t0; }
    while (now_ms() - t0 < WS_SLICE) {
        if (g_ws_at >= WS_RANGE[g_ws_range][1]) {
            if (g_ws_range || (g_ws_on && g_ws_seen == (1 << WS_N) - 1)) { g_ws_at = 0; return 1; }
            g_ws_at = WS_RANGE[++g_ws_range][0];
        }
        if (g_ws_range && g_ws_at == WS_RANGE[0][0]) g_ws_at = WS_RANGE[0][1];     /* looked at first */
        if (own_gone(g_pid)) return 0;            /* never through the page tables of a game that closed */
        ws_read(g_ws_at, buf, sizeof buf);
        ws_look(buf, g_ws_at);
        g_ws_at += WS_CHUNK;
    }
    return 0;
}
/* Off, but shaders may still be patched: known ones went back at once, and one the game moved, or an earlier payload
   run left, can be anywhere. So search until one whole search finds none of ours. */
static void ws_clean(int64_t t) {
    if (!ws_search()) return;
    g_ws_tries++;
    if (!g_ws_back && !g_ws_bad && !ws_mark(0)) {
        lg("Water sun fix: off, every water shader has the game's bytes (search %d)", g_ws_tries);
        return;
    }
    lg("Water sun fix: off, search %d: %d shader(s) put back, %d not", g_ws_tries, g_ws_back, g_ws_bad);
    g_ws_next = t + (g_ws_tries < WS_TELL ? 5000 : 300000);
}
static void ws_tick(void) {
    int gi = cfg_index("Water sun fix");
    int64_t t = now_ms();
    if (gi < 0 || !g_own) return;
    if (g_on[gi] != g_ws_on) {
        if (g_ws_on) ws_all(0);
        ws_reset();
        g_ws_on = g_on[gi];
    }
    if (t < g_ws_next || gta_age_ms() < WS_START) return;
    if (g_ws_mark < 0) {
        uint32_t m;
        if (phys_rw(g_base + WS_MARK, &m, 4, 0)) return;
        g_ws_mark = m != 0;
    }
    if (!g_ws_on) { if (g_ws_mark) ws_clean(t); return; }
    if (g_ws_done) {                      /* found: keep them fixed */
        g_ws_next = t + WS_CHECK;
        if (!ws_all(1)) return;
        lg("Water sun fix: a shader moved: searching again");
        g_ws_done = 0; g_ws_tries = 0; g_ws_next = t + 5000;
        return;
    }
    if (!ws_search()) return;
    g_ws_tries++;
    int n = 0;
    for (int k = 0; k < WS_N; k++) n += g_ws_seen >> k & 1;
    lg("Water sun fix: search %d: %d of %d shaders, %d place(s), %d more left alone, %lld ms", g_ws_tries, n, WS_N, g_ws_n,
       g_ws_more, (long long)(now_ms() - g_ws_t0));
    if (n == WS_N && !ws_mark(1) && !ws_all(1)) {
        g_ws_done = 1; g_ws_next = t + WS_CHECK;
        lg("Water sun fix: on");
        if (!(g_ws_told & 2)) notify("Water sun fix on");
        g_ws_told |= 2;
        return;
    }
    if (g_ws_n) ws_all(0);                /* never some of them */
    g_ws_next = t + (g_ws_tries < WS_TELL ? 20000 : 300000);
    if (g_ws_tries != WS_TELL || g_ws_told) return;
    g_ws_told |= 1;
    notify("Water sun fix: the water shaders it knows are not in this game, so nothing was changed");
}
/* At the game's start: the fix is on, or an earlier payload run may have left patched shaders in this game. */
static int ws_needs_block(uint64_t base) {
    int i = cfg_index("Water sun fix");
    uint32_t m = 0;
    return i >= 0 && (g_on[i] || (!phys_rw(base + WS_MARK, &m, 4, 0) && m == 1));
}
static int wsr_get(void) { int i = cfg_index("Water sun fix"); return i < 0 ? -1 : g_on[i]; }
static int wsr_set(int v) {               /* ws_tick does the rest within 50 ms */
    int i = cfg_index("Water sun fix");
    if (i < 0) return -1;
    g_on[i] = v;
    return 0;
}
#endif
