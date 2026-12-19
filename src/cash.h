/* ATM cash steps (option "ATM cash steps", off by default; payload only, own memory block). Included by vipatch.c.

   At an ATM (withdraw or deposit) the amount moves in fixed linear steps instead of the game's accelerating D-pad:
   D-pad Left / Right $1, L1 / R1 $100, L2 / R2 $1,000. A tap is one step; a held button steps once, waits 320 ms,
   then steps every 75 ms. The ATM's text "Choose how much you would like to ..." gets a second line naming the keys.
   Only the picker's amount is chosen this way: the game still does the transaction with its own limits, and no
   balance is ever written.

   Built on the findings of Amirreza-HQ's hq-cash-control 1.1.2 (MIT, third_party/hq-cash-control/LICENSE): the
   pad read hook (asm/cash_pad.asm), the script VM classes of the ATM picker and their fields, the step rule (write
   the target minus $1 into the picker, then one D-pad pulse so the game makes the last $1 step itself, with its
   sound and its bounds) and the text objects. Left out: its keypad, BuckMe, Jason's Stash, its status page.

   How it runs (game_loop): ca_tick every 50 ms finds the classes (once per game, again after a save load moved
   them) and looks for an open picker: ATM controllers seen before are checked every tick, and a pass over the
   script heap (a slice per tick, then a 1 s rest) finds new ones. While a picker is open ca_fast runs every 4 ms and
   the pad hook hides the six step buttons and the left stick's X from the game. */

#define CA_CAVE    0xE803900u            /* asm/cash_pad.asm, 254 B (gCA in patches.h) */
#define CA_ST      0xE803A00u            /* hook state, struct ca_st */
#define CA_HINT_W  0xE803B00u            /* withdraw text, CA_HINT_N bytes */
#define CA_HINT_D  0xE803C40u            /* deposit text */
#define CA_HINT_N  0x140u
#define CA_GOT     0xA3EA780u            /* GOT slot of scePadReadState (gta6re/atlas/imports.csv) */
#define CA_HQ      0xE7C5C00u            /* caves:ignore: hq-cash-control's state block, only read (magic "CASH") */
#define CA_HQ_MAGIC 0x48534143u
/* script VM (hq-cash-control screen_detect.h, GTA VI 01.002.001) */
#define CA_HEAP_PTR 0xE7C5210u           /* caves:ignore: the game's u64 script heap pointer, below the bss tail */
#define CA_HEAP_SZ  0xE7C5248u           /* caves:ignore: its size (default 0xD00000) */
#define CA_MOD_VA   0x080414000000ull    /* the UI bytecode module where it usually is */
#define CA_MOD_SIZE 0x460000ull
#define CA_MOD_META 0x45B270ull          /* class header +0x28 points here in the module */
#define CA_OFF_CTRL 0x334EF8ull          /* ATM controller class */
#define CA_OFF_STEP 0x316968ull          /* its step widget class */
static const uint64_t CA_H_CTRL[2] = { 0x5595AE7A62A51C7Bull, 0x000008595B70DEA0ull };   /* class +0x10 */
static const uint64_t CA_H_STEP[2] = { 0x32841824BD58CAB9ull, 0x000004C77C66D4A4ull };
#define CA_MAX_AMT  100000000
/* text objects of the resident text bank ({vtable VA 0xA7B7D20, char*}, as the radio wheel label) */
#define CA_TXT_W    0x80616767180ull     /* "Choose how much you would like to withdraw" */
#define CA_TXT_D    0x806167144a0ull     /* "Choose how much you would like to deposit" */
#define CA_TXT_PRE  "Choose how much"
/* ScePadData buttons */
#define CA_UP 0x10u
#define CA_RIGHT 0x20u
#define CA_DOWN 0x40u
#define CA_LEFT 0x80u
#define CA_L2 0x100u
#define CA_R2 0x200u
#define CA_L1 0x400u
#define CA_R1 0x800u
#define CA_MASK (CA_LEFT | CA_RIGHT | CA_L1 | CA_R1 | CA_L2 | CA_R2)
/* steps and timing (hq-cash-control's defaults) */
#define CA_FINE 1
#define CA_MED 100
#define CA_LARGE 1000
#define CA_HOLD_MS 320
#define CA_REPEAT_MS 75
#define CA_GAP_MS 35                      /* after a pulse was taken, before the next one */
#define CA_TRIG_ON 100                    /* analog L2 / R2 press and release */
#define CA_TRIG_OFF 60
#define CA_PASS_REST_MS 1000              /* rest between two heap passes (class search, picker search) */
/* Game paused: byte 1 of ui_time_flags (gta6re/atlas/input-ui.md 0xADB71AC; bit 0x100) is set with the pause menu
   and with the PS button's menu (console 2026-12-18: picker 0x000, pause menu 0x10C, PS menu 0x100). The picker
   takes no input then: its keys go back to the game and no step is made (a step's write would land, its pulse not). */
#define CA_PAUSED  (0xADB71ACu + 1)
#define CA_LEASE_RESET 0                  /* ca_fast sets the hook's dead man (+0x2C) back to this every 4 ms */

struct ca_st {                            /* asm/cash_pad.asm state */
    uint64_t next;                        /* +0x00 what the GOT slot held */
    uint32_t active, mask, raw, seq;      /* +0x08 */
    uint8_t l2, r2, stick, pad0;          /* +0x18 */
    int32_t prim;                         /* +0x1C primary pad handle, 0 = none */
    uint32_t inj, preq, pack, lease;      /* +0x20 pulse button, requests, taken; dead man (reads since our last check) */
    uint64_t calls, pulses;               /* +0x30 */
};
_Static_assert(sizeof(struct ca_st) == 64, "ca_st is the cave's 64 B state");
_Static_assert(offsetof(struct ca_st, prim) == 0x1C && offsetof(struct ca_st, inj) == 0x20 &&
               offsetof(struct ca_st, lease) == 0x2C && offsetof(struct ca_st, calls) == 0x30, "ca_st offsets as in asm/cash_pad.asm");

struct ca_pick {                          /* an open ATM picker */
    uint64_t ctrl, step;                  /* controller and step widget */
    int mode;                             /* 1 or 4 withdraw, 2 deposit */
    int can_dec, can_inc;                 /* the game's arrows */
    int32_t amount, min, max;
    uint64_t amt1, amt2;                  /* the two amount fields */
};
static struct {
    int on;                               /* hook in this game (the option was on and ca_apply put it in or found it) */
    int hq;                               /* hq-cash-control seen: we stay out */
    uint64_t heap, heap_sz, cls_ctrl, cls_step;
    /* class search through the heap (ca_resolve): position and a small set of pointers already looked at */
    uint64_t res_off; size_t res_in; int res_logged; int64_t res_at, res_t0; uint64_t seen[2048];
    /* picker search (ca_find): position in the heap, controllers of this pass and of the last whole pass */
    uint64_t sw_off; uint64_t cand[8], known[8]; int ncand, nknown, pass_logged; int64_t pass_at, pass_t0;
    int drive; struct ca_pick pk; int miss;
    int dir; int l2, r2; int64_t next_ms, done_ms; int busy;
    int steps; int32_t open_amt;
    int64_t health_at;
    int hint_bad, hint_writes;            /* "another text" logged; key line writes this game */
    uint64_t calls_last; int calls_logged; /* hook call count at the last health check */
    uint32_t seq_last; int64_t seq_ms;    /* primary pad reads: when the count last moved */
    int64_t pend_ms; int pend_logged, set_logged, cap_logged;
    int paused, paused_logged;            /* game paused over the open picker: hook inactive until it resumes */
} g_ca;

static void ca_reset(void) { memset(&g_ca, 0, sizeof g_ca); }
static int ca_rd(uint64_t a, void *v, size_t n) { return phys_rw(a, v, n, 0); }
static int ca_wr(uint64_t a, const void *v, size_t n) { return phys_rw(a, (void *)v, n, 1); }
static uint32_t ca_u32(const uint8_t *b, size_t o) { uint32_t v; memcpy(&v, b + o, 4); return v; }
static int32_t ca_i32(const uint8_t *b, size_t o) { int32_t v; memcpy(&v, b + o, 4); return v; }
static uint64_t ca_u64(const uint8_t *b, size_t o) { uint64_t v; memcpy(&v, b + o, 8); return v; }
static int ca_cls_is(uint64_t cls, const uint64_t h[2]) {
    uint64_t c[2];
    return cls && !ca_rd(cls + 0x10, c, 16) && c[0] == h[0] && c[1] == h[1];
}
static int ca_hq_running(void) {
    uint32_t m = 0;
    return !ca_rd(g_base + CA_HQ, &m, 4) && m == CA_HQ_MAGIC;
}

/* ---- hook: put the cave in, then point the GOT slot at it (game stopped, read back).
   0 = in, 1 = already in (payload restart), 2 = hq-cash-control has the pad hook (we stay out), -1 = failed */
static int ca_apply(void) {
    uint64_t cave = g_base + CA_CAVE, slot = 0, real = 0, chk = 0; uint32_t h = 0;
    if (ca_hq_running()) { g_ca.hq = 1; return 2; }   /* its magic "CASH" at rva 0xE7C5C00 (also logged by own_tick) */
    if (!kernel_dynlib_handle(g_pid, "libScePad.sprx", &h) && h) {
        intptr_t r = kernel_dynlib_dlsym(g_pid, h, "scePadReadState");
        if (r > 0) real = (uint64_t)r;
    }
    if (!real) lg("ATM cash steps: libScePad's scePadReadState not found: whatever the GOT slot holds is called");
    if (ca_rd(g_base + CA_GOT, &slot, 8) || !slot) { lg("ATM cash steps: GOT slot %x not readable", CA_GOT); return -1; }
    int st = lines_state(gCA, 1);
    if (slot == cave) {
        if (st != S_DONE) { lg("ATM cash steps: the GOT slot points at our cave but the cave holds other bytes"); return -1; }
        uint32_t z[2] = { 0, CA_MASK };   /* an earlier run may have stopped with a picker open */
        ca_wr(g_base + CA_ST + 8, z, 8);
        return 1;
    }
    if (st == S_DONE && slot != real) {
        /* our cave is in this game already (payload restart) and another mod's hook holds the slot: it may call ours
           next, so ours must not call it (a loop). Ours stays where it is in that chain. */
        uint32_t z[2] = { 0, CA_MASK };
        ca_wr(g_base + CA_ST + 8, z, 8);
        lg("ATM cash steps: our hook is in, the GOT slot holds another mod's hook at %llx: left as it is", (unsigned long long)slot);
        return 1;
    }
    if (st == S_MIXED || st == S_FAIL) { lg("ATM cash steps: cave area at rva %x not free (state %d)", CA_CAVE, st); return -1; }
    if (st == S_ORIG && lines_write(gCA, 1, 1)) { lg("ATM cash steps: cave write at rva %x FAILED", CA_CAVE); return -1; }
    struct ca_st s; memset(&s, 0, sizeof s);
    s.next = slot; s.mask = CA_MASK; s.stick = 1;
    struct ca_st c;
    if (ca_wr(g_base + CA_ST, &s, sizeof s) || ca_rd(g_base + CA_ST, &c, sizeof c) || memcmp(&s, &c, sizeof s)) {
        lg("ATM cash steps: state write at rva %x FAILED", CA_ST); return -1;
    }
    if (own_site_write(g_pid, g_base + CA_GOT, &cave, 8) || ca_rd(g_base + CA_GOT, &chk, 8) || chk != cave) {
        if (g_own_gone) { lg("ATM cash steps: the game closed during the hook write"); return -1; }
        lg("ATM cash steps: GOT write FAILED (slot holds %llx)", (unsigned long long)chk); return -1;
    }
    if (slot == real) lg("ATM cash steps: pad hook in (calls scePadReadState %llx)", (unsigned long long)real);
    else lg("ATM cash steps: pad hook in, after another mod's hook at %llx (scePadReadState is %llx)",
            (unsigned long long)slot, (unsigned long long)real);
    return 0;
}

/* ---- classes: the module where it usually is, else a search of the heap's pointers (a slice per call).
   1 = found, 0 = not yet */
static int ca_mod_ok(uint64_t mod) {
    if (!ca_cls_is(mod + CA_OFF_CTRL, CA_H_CTRL) || !ca_cls_is(mod + CA_OFF_STEP, CA_H_STEP)) return 0;
    g_ca.cls_ctrl = mod + CA_OFF_CTRL; g_ca.cls_step = mod + CA_OFF_STEP;
    return 1;
}
static int ca_heap(void) {
    uint64_t hp = 0, hs = 0;
    if (ca_rd(g_base + CA_HEAP_PTR, &hp, 8) || hp < 0x10000000ull) return 0;
    if (ca_rd(g_base + CA_HEAP_SZ, &hs, 8) || hs < 0x100000ull || hs > 0x4000000ull) hs = 0xD00000ull;
    if (hp != g_ca.heap) { g_ca.heap = hp; g_ca.res_off = 0; g_ca.res_in = 0; memset(g_ca.seen, 0, sizeof g_ca.seen); }
    g_ca.heap_sz = hs;
    return 1;
}
static int ca_resolve(int64_t until) {
    static uint8_t page[0x4000];
    if (!ca_heap()) return 0;
    if (ca_mod_ok(CA_MOD_VA)) {
        lg("ATM cash steps: picker classes found in the UI module at %llx", (unsigned long long)CA_MOD_VA);
        return 1;
    }
    if (now_ms() < g_ca.res_at) return 0;
    if (!g_ca.res_off && !g_ca.res_in) g_ca.res_t0 = now_ms();
    while (now_ms() < until) {
        if (g_ca.res_off >= g_ca.heap_sz) {      /* a whole pass without it: rest, then again (the game may still be loading) */
            if (!g_ca.res_logged) { lg("ATM cash steps: picker classes not found in a heap pass (%lld ms, heap %llx, %llx bytes): still looking",
                                       (long long)(now_ms() - g_ca.res_t0), (unsigned long long)g_ca.heap, (unsigned long long)g_ca.heap_sz); g_ca.res_logged = 1; }
            g_ca.res_off = 0; g_ca.res_in = 0; memset(g_ca.seen, 0, sizeof g_ca.seen); g_ca.res_at = now_ms() + CA_PASS_REST_MS;
            return 0;
        }
        /* one 16 KB page at a time, read again on each call; res_in = where the last call stopped inside it */
        size_t n = g_ca.heap_sz - g_ca.res_off < sizeof page ? (size_t)(g_ca.heap_sz - g_ca.res_off) : sizeof page;
        uint64_t at = g_ca.heap + g_ca.res_off;
        if (ca_rd(at, page, n)) { g_ca.res_off += n; g_ca.res_in = 0; continue; }
        for (size_t i = g_ca.res_in; ; i += 8) {
            if (i + 8 > n) { g_ca.res_off += n; g_ca.res_in = 0; break; }
            uint64_t p = ca_u64(page, i), hd[6];
            if (p < 0x080000000000ull || p >= 0x090000000000ull || (p & 7)) continue;
            if (i > g_ca.res_in && now_ms() >= until) { g_ca.res_in = i; return 0; }   /* time read only before a read */
            uint32_t k = (uint32_t)((p >> 3) * 0x9E3779B9u) & 2047u; int seen = 0;
            for (uint32_t s = 0; s < 32; s++) {
                uint32_t j = (k + s) & 2047u;
                if (g_ca.seen[j] == p) { seen = 1; break; }
                if (!g_ca.seen[j]) { g_ca.seen[j] = p; break; }
            }
            if (seen || ca_rd(p, hd, sizeof hd)) continue;
            uint64_t meta = hd[5];
            if (meta <= p || meta - p >= CA_MOD_SIZE) continue;
            uint64_t mod = meta - CA_MOD_META;
            if ((mod & 0xFFFFull) || !ca_mod_ok(mod)) continue;
            lg("ATM cash steps: picker classes found in the UI module at %llx (heap search, %lld ms)", (unsigned long long)mod,
               (long long)(now_ms() - g_ca.res_t0));
            return 1;
        }
    }
    return 0;
}

/* ---- an open picker at ctrl (hq-cash-control cash_parse_atm_ex). skew: the two amount fields may differ by 1
   (right after our write, before the game's step). 1 = open */
static int ca_parse(uint64_t ctrl, int skew, struct ca_pick *o) {
    uint8_t c[0x90], s[0x50];
    if (ca_rd(ctrl, c, sizeof c) || ca_u64(c, 0) != g_ca.cls_ctrl) return 0;
    uint64_t step = ca_u64(c, 0x48);
    if (step < g_ca.heap || step >= g_ca.heap + g_ca.heap_sz || ca_rd(step, s, sizeof s) || ca_u64(s, 0) != g_ca.cls_step) return 0;
    if ((ca_u32(c, 0x80) & 0x0101u) != 0x0101u) return 0;
    uint32_t f = ca_u32(s, 0x20);
    if (!(f & 1u) || !(f & 0x00010100u)) return 0;
    uint32_t mode = ca_u32(c, 0x64);   /* hq: 1 withdraw, 2 deposit; withdraw read 4 on this console (2026-12-18) */
    if (mode != 1 && mode != 2 && mode != 4) return 0;
    int32_t a1 = ca_i32(c, 0x68), s30 = ca_i32(s, 0x30), s38 = ca_i32(s, 0x38);
    if (a1 < 0 || a1 > CA_MAX_AMT) return 0;
    size_t so = mode == 2 ? 0x38 : mode == 1 ? 0x30 : (s38 == a1 && s30 != a1) ? 0x38 : 0x30;
    int32_t a2 = so == 0x38 ? s38 : s30, d = a1 > a2 ? a1 - a2 : a2 - a1;
    if (d > (skew ? 1 : 0)) return 0;
    int32_t mx = ca_i32(c, 0x70);
    if (mx < a1 || mx > CA_MAX_AMT) mx = a1;        /* no trusted max: never above the amount shown */
    memset(o, 0, sizeof *o);
    o->ctrl = ctrl; o->step = step; o->mode = (int)mode;
    o->can_dec = (f & 0x100u) != 0; o->can_inc = (f & 0x10000u) != 0;
    o->amount = a1; o->max = mx; o->min = a1 < 10 ? a1 : 10;   /* the game's minimum is $10; mx >= a1 */
    o->amt1 = ctrl + 0x68; o->amt2 = step + so;
    return 1;
}

/* ---- picker search. ATM controllers already seen (the ATM menu makes one before its picker opens) are checked every
   call, which is cheap; a pass over the whole heap finds new ones, a slice per call, then rests CA_PASS_REST_MS.
   1 = found (in g_ca.pk) */
static int ca_find(int64_t until) {
    static uint8_t page[0x4000];
    for (int i = g_ca.nknown - 1; i >= 0; i--) if (ca_parse(g_ca.known[i], 0, &g_ca.pk)) return 1;
    if (now_ms() < g_ca.pass_at) return 0;
    if (!g_ca.sw_off) g_ca.pass_t0 = now_ms();
    while (now_ms() < until) {
        if (g_ca.sw_off >= g_ca.heap_sz) {           /* pass done: its controllers become the known ones */
            memcpy(g_ca.known, g_ca.cand, sizeof g_ca.known); g_ca.nknown = g_ca.ncand;
            if (!g_ca.pass_logged) {
                lg("ATM cash steps: first heap pass %lld ms (%llx bytes, %d ATM controllers)",
                   (long long)(now_ms() - g_ca.pass_t0), (unsigned long long)g_ca.heap_sz, g_ca.ncand);
                g_ca.pass_logged = 1;
            }
            g_ca.sw_off = 0; g_ca.ncand = 0; g_ca.pass_at = now_ms() + CA_PASS_REST_MS;
            for (int i = g_ca.nknown - 1; i >= 0; i--) if (ca_parse(g_ca.known[i], 0, &g_ca.pk)) return 1;
            return 0;
        }
        size_t n = g_ca.heap_sz - g_ca.sw_off < sizeof page ? (size_t)(g_ca.heap_sz - g_ca.sw_off) : sizeof page;
        uint64_t at = g_ca.heap + g_ca.sw_off;
        g_ca.sw_off += n;
        if (ca_rd(at, page, n)) continue;
        for (size_t i = 0; i + 8 <= n; i += 8) {
            if (ca_u64(page, i) != g_ca.cls_ctrl) continue;
            if (g_ca.ncand < (int)(sizeof g_ca.cand / sizeof g_ca.cand[0])) g_ca.cand[g_ca.ncand++] = at + i;
            else if (!g_ca.cap_logged) { lg("ATM cash steps: more than 8 ATM controllers in one heap pass: the first 8 are kept"); g_ca.cap_logged = 1; }
        }
    }
    return 0;
}

/* ---- hook state */
static int ca_set_active(int on) {
    struct ca_st s; uint32_t chk = 2;
    if (ca_rd(g_base + CA_ST, &s, sizeof s)) { lg("ATM cash steps: hook state not readable (active %d not set)", on); return -1; }
    s.active = on ? 1u : 0u; s.mask = CA_MASK; s.stick = 1; s.raw = 0; s.l2 = s.r2 = 0; s.prim = 0; s.pack = s.preq; s.lease = 0;
    if (ca_wr(g_base + CA_ST + 8, (uint8_t *)&s + 8, 0x30 - 8) ||   /* +0x08..+0x30: never the next pointer or the counters */
        ca_rd(g_base + CA_ST + 8, &chk, 4) || chk != s.active) { lg("ATM cash steps: hook state write FAILED (active %d)", on); return -1; }
    return 0;
}

/* ---- the ATM text with the keys (written once the hook is in and the classes are found; checked every 2 s, as
   the game may rebuild its texts) */
static void ca_hint_one(uint64_t obj, uint32_t buf, const char *verb) {
    uint64_t pair[2] = { 0, 0 }, mine = g_base + buf; char cur[sizeof CA_TXT_PRE] = "", t[CA_HINT_N];
    int bad = ca_rd(obj, pair, 16) || pair[0] != g_base + 0xA7B7D20u - 0x400000u || !pair[1];
    if (!bad && pair[1] == mine) return;
    if (!bad) bad = ca_rd(pair[1], cur, sizeof cur - 1) || memcmp(cur, CA_TXT_PRE, sizeof cur - 1);
    if (bad) {
        if (!g_ca.hint_bad) lg("ATM cash steps: ATM text object %llx is not the %s text (now): no key line", (unsigned long long)obj, verb);
        g_ca.hint_bad = 1;
        return;
    }
    int n = snprintf(t, sizeof t, "Choose how much you would like to %s~n~"
                     "~INPUT_FRONTEND_LEFT~~INPUT_FRONTEND_RIGHT~ $1   "
                     "~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~ $100   "
                     "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~ $1,000", verb);
    if (n <= 0 || n >= (int)sizeof t) return;
    if (ca_wr(g_base + buf, t, (size_t)n + 1) || ca_wr(obj + 8, &mine, 8)) { lg("ATM cash steps: key line write FAILED"); return; }
    if (++g_ca.hint_writes <= 2) lg("ATM cash steps: key line added to the %s text", verb);
    else if (g_ca.hint_writes == 3) lg("ATM cash steps: the game put its own ATM text back; key line written again (not logged again)");
}
static void ca_hint(void) {
    ca_hint_one(CA_TXT_W, CA_HINT_W, "withdraw");
    ca_hint_one(CA_TXT_D, CA_HINT_D, "deposit");
}

/* ---- one tier from the raw buttons: -3..3, 0 = none (opposite buttons of a tier, or two tiers at once) */
static int ca_tier(uint32_t b, uint8_t l2, uint8_t r2) {
    g_ca.l2 = g_ca.l2 ? l2 >= CA_TRIG_OFF : l2 >= CA_TRIG_ON;
    g_ca.r2 = g_ca.r2 ? r2 >= CA_TRIG_OFF : r2 >= CA_TRIG_ON;
    int fl = !!(b & CA_LEFT), fr = !!(b & CA_RIGHT), ml = !!(b & CA_L1), mr = !!(b & CA_R1), n = 0, d = 0;
    if ((fl && fr) || (ml && mr) || (g_ca.l2 && g_ca.r2)) return 0;
    if (fl || fr) { n++; d = fr ? 1 : -1; }
    if (ml || mr) { n++; d = mr ? 2 : -2; }
    if (g_ca.l2 || g_ca.r2) { n++; d = g_ca.r2 ? 3 : -3; }
    return n == 1 ? d : 0;
}
/* tap = step now; held = again after CA_HOLD_MS, then every CA_REPEAT_MS. Returns the tier to step now, or 0 */
static int ca_repeat(int d, int64_t t) {
    if (!d) { g_ca.dir = 0; return 0; }
    if (d != g_ca.dir) { g_ca.dir = d; g_ca.next_ms = t + CA_HOLD_MS; return d; }
    if (t < g_ca.next_ms) return 0;
    g_ca.next_ms = t - g_ca.next_ms >= CA_REPEAT_MS ? t + CA_REPEAT_MS : g_ca.next_ms + CA_REPEAT_MS;
    return d;
}
/* one step: target clamped to the picker's range, the amount set to one short of it, then a D-pad pulse */
static void ca_step(const struct ca_pick *p, int tier, struct ca_st *s) {
    int32_t delta = (tier < 0 ? -tier : tier) == 1 ? CA_FINE : (tier < 0 ? -tier : tier) == 2 ? CA_MED : CA_LARGE;
    if (tier < 0) delta = -delta;
    if ((delta < 0 && !p->can_dec) || (delta > 0 && !p->can_inc)) return;
    int64_t want = (int64_t)p->amount + delta;
    if (want < p->min) want = p->min;
    if (want > p->max) want = p->max;
    int32_t target = (int32_t)want;
    if (target == p->amount) return;
    int sign = target > p->amount ? 1 : -1;
    int32_t pre = target - sign;
    if (pre != p->amount) {
        int ok = 0;
        for (int i = 0; i < 5 && !ok; i++) {
            int32_t v1 = -1, v2 = -1;
            if (ca_wr(p->amt1, &pre, 4) || ca_wr(p->amt2, &pre, 4)) break;
            ok = !ca_rd(p->amt1, &v1, 4) && !ca_rd(p->amt2, &v2, 4) && v1 == pre && v2 == pre;
            if (!ok) usleep(2000);
        }
        if (!ok) {
            if (!g_ca.set_logged) lg("ATM cash steps: amount %d not set (was %d): step left out (logged once per picker)", (int)pre, (int)p->amount);
            g_ca.set_logged = 1; return;
        }
    }
    uint32_t btn = sign > 0 ? CA_RIGHT : CA_LEFT, req = s->preq + 1;   /* button first: a request never meets an old one */
    if (ca_wr(g_base + CA_ST + 0x20, &btn, 4) || ca_wr(g_base + CA_ST + 0x24, &req, 4)) {
        if (!g_ca.set_logged) lg("ATM cash steps: pulse write FAILED (logged once per picker)");
        g_ca.set_logged = 1; return;
    }
    g_ca.busy = 1; g_ca.steps++; g_ca.pend_ms = now_ms();
}

static void ca_stop(const char *why) {
    if (ca_set_active(0)) lg("ATM cash steps: the hook's own dead man gives the input back within a few seconds");
    lg("ATM cash steps: picker %s (amount $%d, opened at $%d, %d steps)", why, (int)g_ca.pk.amount, (int)g_ca.open_amt, g_ca.steps);
    g_ca.drive = 0; g_ca.miss = 0; g_ca.dir = 0; g_ca.l2 = g_ca.r2 = 0; g_ca.busy = 0; g_ca.pend_logged = g_ca.set_logged = 0;
    g_ca.paused = g_ca.paused_logged = 0;
    g_ca.health_at = 0;                  /* a save load may come next: check the classes at once */
}

/* every 4 ms while a picker is open */
static void ca_fast(void) {
    struct ca_pick p; struct ca_st s;
    if (!g_ca.drive) return;
    if (!ca_parse(g_ca.pk.ctrl, 1, &p)) {
        if (++g_ca.miss >= 5) ca_stop("closed");
        return;
    }
    g_ca.miss = 0; g_ca.pk = p;
    uint8_t pz = 0;
    if (ca_rd(g_base + CA_PAUSED, &pz, 1)) return;
    if (pz) {                                      /* paused: the keys go back to the game, no step */
        if (!g_ca.paused) {
            g_ca.paused = 1; g_ca.dir = 0;
            if (ca_set_active(0)) { ca_stop("left (paused)"); return; }
            if (!g_ca.paused_logged) lg("ATM cash steps: game paused over the picker: its keys go back to the game until it resumes (logged once per picker)");
            g_ca.paused_logged = 1;
        }
        return;
    }
    if (g_ca.paused) {                             /* resumed: drive again from a clean state */
        if (ca_set_active(1)) { ca_stop("left (after a pause)"); return; }
        int64_t t0 = now_ms();
        g_ca.paused = 0; g_ca.dir = 0; g_ca.busy = 0; g_ca.done_ms = t0; g_ca.seq_ms = t0;
        return;
    }
    uint32_t z = CA_LEASE_RESET;
    if (ca_wr(g_base + CA_ST + 0x2C, &z, 4) || ca_rd(g_base + CA_ST, &s, sizeof s)) return;
    int64_t t = now_ms();
    if (!s.active) { ca_stop("given back by the hook (the payload did not check in for a while)"); return; }
    int busy = s.preq != s.pack;
    if (g_ca.busy && !busy) g_ca.done_ms = t;
    g_ca.busy = busy;
    if (busy && t - g_ca.pend_ms > 500 && !g_ca.pend_logged) {
        lg("ATM cash steps: a pulse was not taken for 500 ms (hook calls %llu): a system menu over the game, or another pad hook in front of ours?", (unsigned long long)s.calls);
        g_ca.pend_logged = 1;
    }
    if (s.seq != g_ca.seq_last) { g_ca.seq_last = s.seq; g_ca.seq_ms = t; }
    int d = t - g_ca.seq_ms > 200 ? 0 : ca_tier(s.raw, s.l2, s.r2);   /* no pad read for 200 ms: nothing held */
    if (busy || t - g_ca.done_ms < CA_GAP_MS) { if (!d) g_ca.dir = 0; return; }
    int tier = ca_repeat(d, t);
    if (tier) ca_step(&p, tier, &s);
}

/* every 50 ms while the game runs and the hook is in */
static void ca_tick(void) {
    if (!g_ca.on || g_ca.hq) return;
    int64_t t = now_ms();
    if (t >= g_ca.health_at) {                       /* every 2 s, and right after a picker closed */
        g_ca.health_at = t + 2000;
        if (ca_hq_running()) {
            g_ca.hq = 1;
            if (g_ca.drive) ca_stop("handed over");
            lg("ATM cash steps: HQ Cash Control is running: it has the ATM, ours stays out this game");
            return;
        }
        uint64_t hp = 0;
        if (g_ca.cls_ctrl && (ca_rd(g_base + CA_HEAP_PTR, &hp, 8) || hp != g_ca.heap || !ca_cls_is(g_ca.cls_ctrl, CA_H_CTRL))) {
            lg("ATM cash steps: the script heap or module moved (save load): looking again");
            if (g_ca.drive) ca_stop("lost");
            g_ca.cls_ctrl = g_ca.cls_step = 0; g_ca.nknown = g_ca.ncand = 0; g_ca.sw_off = 0; g_ca.pass_at = 0; g_ca.res_logged = 0;
            g_ca.res_off = 0; g_ca.res_in = 0; g_ca.res_at = 0; memset(g_ca.seen, 0, sizeof g_ca.seen);
        }
        struct ca_st s;
        if (!ca_rd(g_base + CA_ST, &s, sizeof s)) {
            if (s.active && !g_ca.drive) { lg("ATM cash steps: hook was hiding input with no picker open: cleared"); ca_set_active(0); }
            /* only once the classes are found: while the game loads it reads no pad for seconds */
            if (g_ca.cls_ctrl && s.calls == g_ca.calls_last && !g_ca.calls_logged) {
                lg("ATM cash steps: the hook was not called for 2 s (calls %llu): not in the pad read chain?", (unsigned long long)s.calls);
                g_ca.calls_logged = 1;
            }
            g_ca.calls_last = s.calls;
        }
        if (g_ca.cls_ctrl) ca_hint();
    }
    if (g_ca.drive) return;
    if (!g_ca.cls_ctrl) { if (ca_resolve(t + 6)) { g_ca.health_at = 0; g_ca.sw_off = 0; g_ca.ncand = g_ca.nknown = 0; g_ca.pass_at = 0; } return; }
    if (!ca_heap()) return;
    if (!ca_find(t + 6)) return;
    uint8_t pz = 0;
    if (ca_rd(g_base + CA_PAUSED, &pz, 1) || pz) return;   /* paused: start driving once the game resumes */
    if (ca_set_active(1)) { g_ca.on = 0; lg("ATM cash steps: off for this game (the hook state cannot be written)"); return; }
    g_ca.drive = 1; g_ca.miss = 0; g_ca.steps = 0; g_ca.open_amt = g_ca.pk.amount; g_ca.dir = 0; g_ca.busy = 0; g_ca.done_ms = 0;
    g_ca.l2 = g_ca.r2 = 0; g_ca.seq_ms = t; g_ca.pend_logged = g_ca.set_logged = 0;
    lg("ATM cash steps: %s picker open at %llx (amount $%d, range $%d..$%d)", g_ca.pk.mode == 2 ? "deposit" : "withdraw",
       (unsigned long long)g_ca.pk.ctrl, (int)g_ca.pk.amount, (int)g_ca.pk.min, (int)g_ca.pk.max);
}
