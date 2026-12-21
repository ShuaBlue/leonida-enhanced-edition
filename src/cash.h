/* ATM cash steps (option "ATM cash steps", off by default; payload only, own memory block). Included by vipatch.c.

   At an ATM (withdraw or deposit) the amount moves in fixed linear steps instead of the game's accelerating D-pad:
   D-pad Left / Right $1, L1 / R1 $100, L2 / R2 $1,000. A tap is one step; a held button steps once, waits 320 ms,
   then steps every 75 ms. The first picker shows a notification naming the keys.
   Only the picker's amount is chosen this way: the game still does the transaction with its own limits, and no
   balance is ever written.

   Built on the findings of Amirreza-HQ's hq-cash-control 1.1.2 (MIT, third_party/hq-cash-control/LICENSE): the
   pad read hook (asm/cash_pad.asm), the script VM classes of the ATM picker and their fields, the step rule (write
   the target minus $1 into the picker, then one D-pad pulse so the game makes the last $1 step itself, with its
   sound and its bounds). Left out: its keypad, BuckMe, Jason's Stash, its status page.

   How it runs (game_loop): ca_tick every 50 ms finds the classes (once per game, again after a save load moved
   them) and looks for an open picker: ATM controllers seen before are checked every tick, and a pass over the
   script heap (a slice per tick, then a 1 s rest) finds new ones. While a picker is open ca_fast runs every 4 ms and
   the pad hook hides the six step buttons and the left stick's X from the game. */

#define CA_CAVE    0xE803900u            /* asm/cash_pad.asm, 254 B (gCA in patches.h) */
#define CA_ST      0xE803A00u            /* hook state, struct ca_st */
#define CA_GOT     0xA346878u            /* GOT slot of scePadReadState (gta6re/atlas/imports.csv) */
/* hq-cash-control (read at 3fc2822, its 1.1.7) has no 01.003.001 build: every address in it is 01.002.001's, so no
   fixed address of its state can be checked here. From 1.1.3 on it keeps that state (magic "CASH" at +0) in its own
   memory block and points scePadReadState's GOT slot at its pad hook, block +0x100. ca_hq_running follows that layout:
   it reads only through the pointer found in our GOT slot, never a fixed game address. It looks one hook deep: with
   another mod's hook in front of HQ's it is not seen (the README says not to run the two together). */
#define CA_HQ_MAGIC 0x48534143u
#define CA_HQ_HOOK  0x100u                /* its pad hook's offset in its block (CASH_OWN_PAD_OFF) */
/* Script heap moved. The controller and step widget fields were read on the console with 01.003.001 (rounds 1 to 3). */
#define CA_HEAP_PTR 0xE6E1AD0u           /* caves:ignore: the game's u64 script heap pointer, below the bss tail */
#define CA_HEAP_SZ  0xE6E1B08u           /* caves:ignore: its size (default 0xD00000) */
#define CA_MOD_VA   0x080414000000ull    /* the UI bytecode module where it usually is */
#define CA_MOD_SIZE 0x460000ull
/* 01.003.001 module, read on the console 2026-12-21: both classes and the meta block moved. The top half of a
   class's second word is its index in the module's type table (0x88-byte records), so the controller's went from
   0x859 to 0x857 when two earlier types were removed; it says nothing about the controller's own fields. */
#define CA_MOD_META 0x45C300ull          /* class header +0x28 points here in the module */
#define CA_OFF_CTRL 0x335E48ull          /* ATM controller class */
#define CA_OFF_STEP 0x3179C8ull          /* its step widget class */
static const uint64_t CA_H_CTRL[2] = { 0x5595AE7A62A51C7Bull, 0x000008575B70DEA0ull };   /* class +0x10 */
static const uint64_t CA_H_STEP[2] = { 0x32841824BD58CAB9ull, 0x000004C77C66D4A4ull };
#include "cash_picker.h"
#define CA_GAP_MS 35                      /* after a pulse was taken, before the next one */
#define CA_PASS_REST_MS 1000              /* rest between two heap passes (class search, picker search) */
/* Game paused: byte 1 of ui_time_flags (gta6re/atlas/input-ui.md 0xAD0E3DC; bit 0x100) is set with the pause menu
   and with the PS button's menu (console 2026-12-18: picker 0x000, pause menu 0x10C, PS menu 0x100). The picker
   takes no input then: its keys go back to the game and no step is made (a step's write would land, its pulse not). */
#define CA_PAUSED  (0xAD0E3DCu + 1)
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

static struct {
    int on;                               /* hook in this game (the option was on and ca_apply put it in or found it) */
    int hq;                               /* hq-cash-control seen: we stay out */
    uint64_t heap, heap_sz, cls_ctrl, cls_step;
    /* class search through the heap (ca_resolve): position and a small set of pointers already looked at */
    uint64_t res_off; size_t res_in; int res_logged; int64_t res_at, res_t0; uint64_t seen[2048];
    /* picker search (ca_find): position in the heap, controllers of this pass and of the last whole pass */
    uint64_t sw_off; uint64_t cand[8], known[8]; int ncand, nknown, pass_logged; int64_t pass_at, pass_t0;
    int drive; struct ca_pick pk; int miss;
    struct ca_buttons keys; int64_t done_ms; int busy;
    int steps; int32_t open_amt;
    int64_t health_at;
    int hint_shown;
    uint64_t calls_last; int calls_logged; /* hook call count at the last health check */
    uint32_t seq_last; int64_t seq_ms;    /* primary pad reads: when the count last moved */
    int64_t pend_ms; int pend_logged, set_logged, cap_logged;
    int paused, paused_logged;            /* game paused over the open picker: hook inactive until it resumes */
} g_ca;

static void ca_reset(void) { memset(&g_ca, 0, sizeof g_ca); }
static int ca_rd(uint64_t a, void *v, size_t n) { return phys_rw(a, v, n, 0); }
static int ca_wr(uint64_t a, const void *v, size_t n) { return phys_rw(a, (void *)v, n, 1); }
static int ca_cls_is(uint64_t cls, const uint64_t h[2]) {
    uint64_t c[2];
    return cls && !ca_rd(cls + 0x10, c, 16) && c[0] == h[0] && c[1] == h[1];
}
static int ca_hq_running(void) {          /* the GOT slot holds hq-cash-control's hook (see CA_HQ_HOOK) */
    uint64_t slot = 0; uint32_t m = 0;
    if (ca_rd(g_base + CA_GOT, &slot, 8) || slot < CA_HQ_HOOK || slot == g_base + CA_CAVE) return 0;
    return !ca_rd(slot - CA_HQ_HOOK, &m, 4) && m == CA_HQ_MAGIC;
}

/* ---- hook: put the cave in, then point the GOT slot at it (game stopped, read back).
   0 = in, 1 = already in (payload restart), 2 = hq-cash-control has the pad hook (we stay out), -1 = failed */
static int ca_apply(void) {
    uint64_t cave = g_base + CA_CAVE, slot = 0, real = 0, chk = 0; uint32_t h = 0;
    if (ca_hq_running()) { g_ca.hq = 1; return 2; }   /* its hook in the GOT slot (also logged by own_tick) */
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
    if (ca_rd(g_base + CA_HEAP_SZ, &hs, 8) || hs < 0x100000ull || hs > 0x4000000ull || hp > UINT64_MAX - hs) return 0;
    if (hp != g_ca.heap || hs != g_ca.heap_sz) { g_ca.heap = hp; g_ca.res_off = 0; g_ca.res_in = 0; memset(g_ca.seen, 0, sizeof g_ca.seen); }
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

static int ca_parse(uint64_t ctrl, int skew, struct ca_pick *o) {
    return ca_read_picker(ca_rd, g_ca.heap, g_ca.heap_sz, g_ca.cls_ctrl, g_ca.cls_step, ctrl, skew, o);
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

/* one step: target clamped to the picker's range, the amount set to one short of it, then a D-pad pulse */
static void ca_step(const struct ca_pick *p, int step, struct ca_st *s) {
    int32_t target = ca_target(p, step);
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
    g_ca.drive = 0; g_ca.miss = 0; g_ca.keys = (struct ca_buttons){0}; g_ca.busy = 0; g_ca.pend_logged = g_ca.set_logged = 0;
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
    if (!ca_same_picker(&g_ca.pk, &p)) { ca_stop("changed"); return; }
    g_ca.miss = 0; g_ca.pk = p;
    uint8_t pz = 0;
    if (ca_rd(g_base + CA_PAUSED, &pz, 1)) return;
    if (pz) {                                      /* paused: the keys go back to the game, no step */
        if (!g_ca.paused) {
            g_ca.paused = 1; g_ca.keys = (struct ca_buttons){0};
            if (ca_set_active(0)) { ca_stop("left (paused)"); return; }
            if (!g_ca.paused_logged) lg("ATM cash steps: game paused over the picker: its keys go back to the game until it resumes (logged once per picker)");
            g_ca.paused_logged = 1;
        }
        return;
    }
    if (g_ca.paused) {                             /* resumed: drive again from a clean state */
        if (ca_set_active(1)) { ca_stop("left (after a pause)"); return; }
        int64_t t0 = now_ms();
        g_ca.paused = 0; g_ca.keys = (struct ca_buttons){0}; g_ca.busy = 0; g_ca.done_ms = t0; g_ca.seq_ms = t0;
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
    if (t - g_ca.seq_ms > 200) { g_ca.keys = (struct ca_buttons){0}; return; }
    int step = ca_input(&g_ca.keys, s.raw, s.l2, s.r2, t, busy || !p.in_sync || t - g_ca.done_ms < CA_GAP_MS);
    if (step) ca_step(&p, step, &s);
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
        uint64_t hp = 0, hs = 0;
        if (g_ca.cls_ctrl && (ca_rd(g_base + CA_HEAP_PTR, &hp, 8) || hp != g_ca.heap ||
                             ca_rd(g_base + CA_HEAP_SZ, &hs, 8) || hs != g_ca.heap_sz ||
                             !ca_cls_is(g_ca.cls_ctrl, CA_H_CTRL) || !ca_cls_is(g_ca.cls_step, CA_H_STEP))) {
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
    }
    if (g_ca.drive) return;
    if (!g_ca.cls_ctrl) { if (ca_resolve(t + 6)) { g_ca.health_at = 0; g_ca.sw_off = 0; g_ca.ncand = g_ca.nknown = 0; g_ca.pass_at = 0; } return; }
    if (!ca_heap()) return;
    if (!ca_find(t + 6)) return;
    uint8_t pz = 0;
    if (ca_rd(g_base + CA_PAUSED, &pz, 1) || pz) return;   /* paused: start driving once the game resumes */
    if (ca_set_active(1)) { g_ca.on = 0; lg("ATM cash steps: off for this game (the hook state cannot be written)"); return; }
    g_ca.drive = 1; g_ca.miss = 0; g_ca.steps = 0; g_ca.open_amt = g_ca.pk.amount; g_ca.keys = (struct ca_buttons){0}; g_ca.busy = 0; g_ca.done_ms = 0;
    g_ca.seq_ms = t; g_ca.pend_logged = g_ca.set_logged = 0;
    if (!g_ca.hint_shown) {
        notify("ATM steps\nD-pad Left / Right $1, L1 / R1 $100, L2 / R2 $1,000");
        g_ca.hint_shown = 1;
    }
    lg("ATM cash steps: %s picker open at %llx (amount $%d, range $%d..$%d)", g_ca.pk.mode == 2 ? "deposit" : "withdraw",
       (unsigned long long)g_ca.pk.ctrl, (int)g_ca.pk.amount, (int)g_ca.pk.min, (int)g_ca.pk.max);
}
