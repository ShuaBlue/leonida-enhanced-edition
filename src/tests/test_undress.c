#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "undress/undress.c"

/* The shipped No clothing logic against a small model of the game's request pool. It tests the decisions, not the
   game's field offsets. */
struct state S;
u8 *PLAYER, *PEDS, *CATEGORIES;
u8 OUTFIT_LOCK[8], REQS[8 * 0x80];
u32 REQ_COUNT = 8, UI_FLAGS;
u16 CATEGORY_COUNT = 1;

enum { HEAD = 1, SHIRT, PANTS, SHOES, WATCH, DRESS, UNKNOWN, UNKNOWN2, HAIR = 0x864B03AE, HELMET = 0x119F1244, BAG = 0xA0D27180 };
enum { LOADS, AT_ONCE, FAILS_AT_ONCE, REFUSED };                /* what the next commit does */
static struct item lists[8][64];
static struct { u32 hash, variation, unused[2], group; } worn_now[48];
static u32 worn_n, applied;
static u8 items[48][0x60], outfit[0x400], blocks[16][3 * 0x28], peds[3][0x100], models[2][0x80], pool[0x40], cats[0x28];
static u32 generations[3] = {0, 0x40000, 0x80000};
static int share, next_commit, delay, disk_full, dlc_gone;      /* delay: frames until the game applies a finished request */
static struct item queued[64];
static u32 queued_n, queued_at;

static void wear(const struct item *l, u32 n) {
    struct item in[48];
    assert(n <= 48);
    memcpy(in, l, n * sizeof *l);
    worn_n = AT(outfit, 0x160, u32) = n;
    for (u32 i = 0; i < n; i++) {
        worn_now[i].hash = in[i].hash; worn_now[i].variation = in[i].variation;
        AT(items[i], 0x54, u32) = in[i].hash;                  /* item hash = category in this model */
        AT(outfit, 0x168 + i / 3 * 8, u8 *) = blocks[i / 3];
        AT(blocks[i / 3], i % 3 * 0x28, u8 *) = items[i];
        AT(blocks[i / 3], i % 3 * 0x28 + 8, void *) = &worn_now[i];
    }
}
void lock(void *l) { (void)l; }
void unlock(void *l) { (void)l; }
u8 *outfit_of(u32 e) { return e == 7 ? outfit : 0; }
void request_new(u32 *h, u8 *shared, u32 kind) {
    *h = NO_REQUEST; *shared = (u8)share;
    if (share) { *h = 1u << 16; return; }                      /* one the game is still working on */
    for (u32 i = 0; i < REQ_COUNT; i++) {
        u8 *r = REQS + i * 0x80;
        if (AT(r, 0x7A, u8)) continue;
        *h = (u32)++AT(r, 0x78, u16) << 16 | i;
        AT(r, 0x7A, u8) = 1; AT(r, 0x60, u8) = (u8)kind; AT(r, 0x4C, u32) = 0; AT(r, 0x50, struct item *) = lists[i];
        AT(r, 0x7B, u8) = AT(r, 0x7C, u8) = AT(r, 0x7D, u8) = 0;
        return;
    }
}
void request_free(u32 h) { assert(request(h)); AT(request(h), 0x7A, u8) = AT(request(h), 0x7C, u8) = 0; }
u32 item_remove(u32 hash, u32 h) {
    u8 *r = request(h); struct item *l = AT(r, 0x50, struct item *); u32 n = 0;
    for (u32 i = 0; i < AT(r, 0x4C, u32); i++) if (l[i].hash != hash) l[n++] = l[i];
    AT(r, 0x4C, u32) = n;
    return 1;
}
u32 item_add(const struct item *it, u32 h, u32 no_body, u32 body_only) {
    u8 *r = request(h); struct item *l = AT(r, 0x50, struct item *);
    int body = body_part(it->hash) == 1;
    if (body ? no_body : body_only) return 0;
    for (u32 i = 0; i < AT(r, 0x4C, u32); i++) if (l[i].hash == it->hash) { l[i] = *it; return 1; }
    l[AT(r, 0x4C, u32)++] = *it;
    return 1;
}
void capture_item(u32 *h, u32 body, u32 group, u32 hash, u32 variation, u32 *done, u32 no_body, u32 body_only) {
    assert(body == 2 && group == 0 && done[64] == 0);
    if (!dlc_gone) item_add(&(struct item){hash, variation}, *h, no_body, body_only);
}
u32 capture(u8 *p, u32 h, u32 what) {
    assert(p == PLAYER && AT(request(h), 0x7B, u8) == 1);
    for (u32 i = 0; i < worn_n; i++)
        if (what == EVERYTHING || body_part(worn_now[i].hash)) item_add((struct item *)&worn_now[i], h, 0, 0);
    return 1;
}
u32 commit(u32 h, u32 now, struct call on, struct call off) {
    static u32 args[2];
    u8 *r = request(h);
    int how = next_commit;
    next_commit = LOADS;
    memcpy(args, on.data, sizeof args);
    assert(now == 1 && args[0] == ref_of(PLAYER) && args[1] == h && *(u32 *)off.data == h);
    AT(r, 0x7C, u8) = 1;                                       /* as 0x5B3F720: +0x7D only once the load has started */
    if (how == REFUSED) return 0;
    if (how == FAILS_AT_ONCE) { off.run(&args[1]); return 0; } /* frees the slot */
    if (how == AT_ONCE) on.run(args);
    AT(r, 0x7D, u8) = 1;
    applied = h;
    return 1;
}
u32 slot_has(u32 body, u32 slot, u32 tag) { (void)body; (void)slot; (void)tag; return 0; }
void dress(void *p) {                                          /* 0x7C1B480: on the ped if it still is the same one, then freed */
    u32 *a = p; u8 *r = request(a[1]);
    assert(r && AT(r, 0x7C, u8));
    if (AT(r, 0x7D, u8) && a[0] == ref_of(PLAYER) && !guard(PLAYER, r)) {
        queued_n = AT(r, 0x4C, u32); queued_at = S.frame;
        memcpy(queued, AT(r, 0x50, struct item *), queued_n * sizeof *queued);
        if (!delay) { wear(queued, queued_n); queued_n = 0; }
    }
    request_free(a[1]);
}
void dress_copy(void *a, const void *b) { (void)a; (void)b; }
void drop_request(void *p) { request_free(*(u32 *)p); }
void handle_copy(void *a, const void *b) { (void)a; (void)b; }
void nothing(void *p) { (void)p; }

static void store(void) { if (disk_full) return; for (int n = 0; n < 2; n++) S.who[n].stored = S.who[n].version; }   /* the payload */
static u32 buttons(u32 held) {
    u8 p[0x100] = {0};
    AT(p, 0x30, u32) = held; AT(p, 0x78, float) = held & UP ? 1 : 0;
    pad(p);
    assert((AT(p, 0x78, float) != 0) == !!(AT(p, 0x30, u32) & UP));
    return AT(p, 0x30, u32);
}
static void run(int frames) {
    for (int i = 0; i < frames; i++) {
        buttons(0);
        if (queued_n && S.frame - queued_at >= (u32)delay) { wear(queued, queued_n); queued_n = 0; }
        for (int k = 0; k < SAMPLE_CALLS; k++) tick(0);
        store();
    }
}
static int press(void) {                                       /* 1 = used, and then the game never sees Up */
    buttons(R3);
    int used = buttons(R3 | UP) == R3;
    assert(buttons(R3 | UP) == (used ? R3 : (R3 | UP)) && buttons(UP) == (used ? 0 : UP) && buttons(0) == 0);
    tick(0);
    return used;
}
static void finish(int fails) {                                /* the list is stored, the load ends, the game applies it */
    run(3);
    u32 a[2] = {ref_of(PLAYER), applied};
    if (fails) failed(&a[1]); else ready(a);
    run(5 + delay);
}
static int in_use(void) { int n = 0; for (u32 i = 0; i < REQ_COUNT; i++) n += REQS[i * 0x80 + 0x7A]; return n; }
static void script_dresses(const struct item *l, u32 n) {
    u8 shared; u32 h;
    request_new(&h, &shared, KIND_SCRIPT);
    for (u32 i = 0; i < n; i++) item_add(&l[i], h, 0, 0);
    AT(request(h), 0x7C, u8) = AT(request(h), 0x7D, u8) = 1;
    dress((u32[]){ref_of(PLAYER), h});
    run(5);
}
static int has(u32 hash, u32 variation) {
    for (u32 i = 0; i < worn_n; i++) if (worn_now[i].hash == hash) return worn_now[i].variation == variation;
    return 0;
}
static void play(int n, int entity) { PLAYER = peds[entity]; AT(PLAYER, 0x20, u8 *) = models[n]; AT(PLAYER, 0x9C, u32) = 7; }

static const struct item full[] = {{HEAD, 1}, {HAIR, 5}, {SHIRT, 2}, {PANTS, 3}, {SHOES, 4}, {WATCH, 5}};
static const struct item other[] = {{HEAD, 1}, {HAIR, 5}, {SHIRT, 9}, {PANTS, 9}, {SHOES, 9}, {WATCH, 9}};
static const struct item gown[] = {{HEAD, 1}, {HAIR, 5}, {DRESS, 7}};
static const struct item two[] = {{HEAD, 1}, {HAIR, 5}, {DRESS, 7}, {SHOES, 4}};
static const struct item nude[] = {{HEAD, 1}, {HAIR, 5}, {UNKNOWN, 1}, {UNKNOWN2, 1}, {HELMET, 1}, {BAG, 1}};
static const struct item biker[] = {{HEAD, 1}, {HAIR, 5}, {HELMET, 1}, {BAG, 1}};
static int wears(const struct item *l) { return worn_n >= 6 && has(SHIRT, l[2].variation) && has(PANTS, l[3].variation) && has(SHOES, l[4].variation); }
static int undressed(void) { return !has(SHIRT, 2) && !has(PANTS, 3) && !has(SHIRT, 9) && !has(DRESS, 7) && has(HEAD, 1) && has(HAIR, 5); }
#define SAME(a, b) (!memcmp(&(a), &(b), sizeof(a)))

static void new_game(int n, const struct item *l, u32 count) { /* a fresh process; the payload puts the stored lists in */
    struct who kept[2];
    memcpy(kept, S.who, sizeof kept);
    memset(&S, 0, sizeof S);
    memset(REQS, 0, sizeof REQS);
    queued_n = 0;
    for (int i = 0; i < 2; i++) {
        S.who[i].count = kept[i].count; S.who[i].undressed = kept[i].undressed; S.who[i].left = kept[i].left;
        memcpy(S.who[i].list, kept[i].list, sizeof kept[i].list);
    }
    play(n, 1); wear(l, count);
    run(3);
    assert(S.ready == NOT_NOW && S.calls == 0);                /* nothing before the lists are in */
    S.loaded = 1;
    run(3);
}

int main(void) {
    PEDS = pool; CATEGORIES = cats;
    AT(cats, 0, u32) = HEAD; AT(cats, 0x20, u8) = 1;
    AT(pool, 0, u8 *) = peds[0]; AT(pool, 8, u32) = 0x100; AT(pool, 0x20, u32 *) = generations;
    AT(models[0], 0x60, u64) = 0xFBF1DAE41545B75Dull; AT(models[1], 0x60, u64) = 0x6B13B6B43F959856ull;

    /* the first game ever, with an undressed player: the game keeps the button, the payload can say why. A helmet does not count */
    new_game(0, nude, 2);
    assert(!press() && S.empty == 1 && S.why == NOTHING_KEPT && S.pressed == 0 && S.off_failed == 0);
    new_game(0, biker, 4);
    assert(!press() && S.empty == 1 && S.who[0].count == 0);

    /* more pieces than the list holds: not taken off, and the payload can say why */
    struct item many[PIECES + 1];
    for (u32 i = 0; i < PIECES + 1; i++) many[i] = (struct item){i ? 100 + i : HEAD, 1};
    new_game(0, many, PIECES + 1);                             /* 40 and the head */
    assert(S.ready == READY && S.clothes == PIECES);
    CATEGORY_COUNT = 0; run(2);                                /* the head counts as clothes too */
    assert(!press() && S.why == TOO_MANY && S.empty == 1 && S.off_failed == 0);
    CATEGORY_COUNT = 1;

    for (int n = 0; n < 2; n++) {
        memset(S.who, 0, sizeof S.who);
        new_game(n, full, 6);
        struct who *w = &S.who[n];
        assert(!w->count && !w->version && !w->undressed && S.garments == 4);   /* no list before the first press */

        /* the combo: only a new D-pad Up while R3 is held; everything else reaches the game */
        assert(buttons(UP) == UP && buttons(UP | R3) == (UP | R3) && buttons(0) == 0);
        assert(buttons(R3 | L2) && buttons(R3 | L2 | UP) == (R3 | L2 | UP) && buttons(0) == 0);
        UI_FLAGS = 8; assert(!press()); UI_FLAGS = 0;
        AT(models[n], 0x60, u64) ^= 1; run(2); assert(!press()); AT(models[n], 0x60, u64) ^= 1; run(2);

        /* nothing comes off before the list is on disk; when it never is, the press fails once and the clothes stay */
        disk_full = 1;
        assert(press() && S.doing == STORING && w->count == 4 && w->stored != w->version && !w->undressed && in_use() == 0);
        run(60); assert(wears(full) && !press() && S.off_failed == 0);
        run(STORE_FRAMES);
        assert(wears(full) && !S.doing && !w->undressed && S.off_failed == 1 && S.undressed == 0);
        disk_full = 0; run(2);
        /* the outfit changes while the list waits: the new one is stored */
        disk_full = 1; w->count = 0;
        assert(press()); run(2); wear(other, 6); run(2); disk_full = 0; finish(0);
        assert(undressed() && w->undressed && w->count == 4 && w->list[0].variation == 9);
        assert(press()); finish(0); assert(wears(other) && !w->undressed);
        wear(full, 6); run(3);
        S.off_failed = S.undressed = S.dressed = 0;

        /* off and on, slowly, and the outfit still in memory (commit calls back at once) both ways */
        for (int i = 0; i < 4; i++) {
            next_commit = i & 1 ? AT_ONCE : LOADS;
            assert(press());
            if (i & 1) run(5); else finish(0);
            assert(undressed() && worn_n == 2 && in_use() == 0 && S.clothes == 0 && w->undressed && w->count == 4 && w->left == 0);
            next_commit = i & 2 ? AT_ONCE : LOADS;
            assert(press());
            if (i & 2) run(5); else finish(0);
            assert(wears(full) && has(WATCH, 5) && in_use() == 0 && !w->undressed && !S.doing);
        }
        assert(S.undressed == 4 && S.dressed == 4 && S.off_failed == 0 && S.on_failed == 0);

        /* dressing fails in every way: told once each, still undressed, still able to dress */
        assert(press()); finish(0);
        for (int how = FAILS_AT_ONCE; how <= REFUSED; how++) {
            next_commit = how;
            assert(press() && undressed() && w->undressed && in_use() == 0);
            run(3);
            assert(S.on_failed == (u32)how - 1);
        }
        assert(press()); finish(1);                            /* the load fails later */
        assert(undressed() && w->undressed && in_use() == 0 && S.on_failed == 3 && w->count == 4);
        share = 1; assert(press()); share = 0; run(3);
        assert(undressed() && w->undressed && S.on_failed == 4);
        dlc_gone = 1; assert(press()); finish(0);              /* the game knows none of the pieces: lands without them */
        assert(S.on_failed == 4 && S.doing == PUTTING_ON);
        run(SETTLE_FRAMES); dlc_gone = 0;
        assert(undressed() && w->undressed && S.on_failed == 5 && !S.doing);
        assert(press()); finish(0);
        assert(wears(full) && !w->undressed && S.off_failed == 0 && S.dressed == 5);

        /* undressing fails: nothing changes, told once, and the next press works */
        next_commit = FAILS_AT_ONCE; assert(press()); run(3);
        assert(wears(full) && !w->undressed && in_use() == 0 && S.off_failed == 1);
        assert(press()); finish(1);
        assert(wears(full) && !w->undressed && S.off_failed == 2);

        /* two quick presses: the second goes to the game while the first is loading */
        assert(press()); run(1);
        assert(!press() && in_use() == 1);
        finish(0);
        assert(undressed() && press()); run(1);
        assert(!press());
        finish(0);
        assert(wears(full) && in_use() == 0 && !w->undressed);

        /* S4: the game applies the change four seconds after the request is through: undressed all the time, the story's
           outfit in between stays off, and a second press waits */
        delay = 240;
        assert(press()); run(3); ready((u32[]){ref_of(PLAYER), applied}); run(200);
        assert(wears(full) && S.doing == TAKING_OFF && w->undressed && !press());
        delay = 0; { struct item q[64]; u32 qn = queued_n; memcpy(q, queued, sizeof q); u32 blocked = S.blocked;
            script_dresses(full, 6); assert(S.blocked == blocked + 1); memcpy(queued, q, sizeof q); queued_n = qn; }
        delay = 240; run(60);
        assert(undressed() && w->undressed && !S.doing && S.undressed == 7);
        delay = 0;
        script_dresses(full, 6);
        assert(undressed() && w->undressed);
        delay = 240; assert(press()); finish(0); delay = 0;
        assert(wears(full) && !w->undressed);
        /* never applied: told once, the clothes are still on, not "undressed" */
        delay = 1 << 30;
        assert(press()); run(3); ready((u32[]){ref_of(PLAYER), applied}); run(SETTLE_FRAMES + 5);
        assert(wears(full) && !w->undressed && !S.doing && S.off_failed == 3);
        delay = 0; queued_n = 0;

        /* a load that never ends does not block the combo for good */
        assert(press()); run(5);
        assert(!press());
        run(LOAD_FRAMES + SETTLE_FRAMES + 5);
        assert(S.off_failed == 4 && !w->undressed && press());
        memset(REQS, 0, sizeof REQS); S.lost = 1; run(5);
        assert(!S.doing && wears(full));

        /* the story's outfit stays off, another one goes on, and afterwards the story's goes on again */
        S.blocked = S.blocked_late = S.let_through = 0;
        assert(press()); finish(0);
        script_dresses(full, 6);
        assert(undressed() && S.blocked == 1 && S.blocked_late == 0);
        run(2 * STORY_FRAMES);
        script_dresses(full, 6);
        assert(undressed() && S.blocked == 2 && S.blocked_late == 1);
        script_dresses(other, 6);
        assert(wears(other) && !w->undressed && S.let_through == 1);
        script_dresses(full, 6);
        assert(wears(full) && S.blocked == 2);
        /* S2: the same with a one-piece mission outfit */
        assert(press()); finish(0);
        script_dresses(full, 6); run(2 * STORY_FRAMES);
        script_dresses(gown, 3);
        assert(has(DRESS, 7) && !w->undressed && S.blocked == 3);
        script_dresses(full, 6);
        assert(wears(full) && S.blocked == 3);

        /* S3: swimwear after four pieces, never undressed: the press takes it off and puts it back, nothing else */
        wear(gown, 3); run(5);
        assert(press()); finish(0);
        assert(undressed() && w->undressed && w->count == 1);
        assert(press()); finish(0);
        assert(has(DRESS, 7) && worn_n == 3 && !w->undressed);

        /* the same single piece on a new ped (another save): dressed */
        assert(press()); finish(0);
        generations[1] ^= 0x100000; wear(gown, 3); run(5);
        assert(!w->undressed);
        /* a dress and a helmet, the load fails and the helmet is put away meanwhile: still dressed */
        static const struct item ride[] = {{HEAD, 1}, {HAIR, 5}, {DRESS, 7}, {HELMET, 1}};
        wear(ride, 4); run(5);
        assert(press()); run(3); wear(ride, 3); finish(1);
        assert(!w->undressed && w->count == 2 && has(DRESS, 7));

        /* S1: what the game adds while undressed never replaces the list, of one, two or four pieces */
        static const struct { const struct item *l; u32 n; } outfits[] = {{gown, 3}, {two, 4}, {full, 6}};
        for (u32 o = 0; o < 3; o++) {
            wear(outfits[o].l, outfits[o].n); run(5);
            assert(press()); finish(0);
            struct piece list[PIECES];
            memcpy(list, w->list, sizeof list);
            u32 version = w->version;
            for (u32 k = 3; k <= 6; k++) { wear(nude, k); run(5); }
            for (u32 k = 6; k >= 2; k--) { wear(nude, k); run(5); }
            wear(biker, 4); run(5);
            assert(w->undressed && w->version == version && w->count == outfits[o].n - 2 && SAME(list, w->list));
            assert(press()); finish(0);
            for (u32 i = 2; i < outfits[o].n; i++) assert(has(outfits[o].l[i].hash, outfits[o].l[i].variation));
            assert(!w->undressed && has(HELMET, 1));
        }

        /* a wardrobe outfit that does not come from a script request */
        wear(full, 6); run(5);
        assert(press()); finish(0);
        wear(other, 6); run(5);
        assert(!w->undressed && press()); finish(0);
        assert(undressed() && press()); finish(0);
        assert(wears(other));                                  /* the latest outfit is the one that comes back */

        /* a character switch while undressed, and back to a new ped of the first one, still undressed */
        assert(press()); finish(0);
        play(!n, 2); wear(full, 6); run(5);
        assert(!S.who[!n].undressed && w->undressed);          /* S5: the row still sees it */
        assert(press()); finish(0);
        assert(S.who[!n].undressed && press()); finish(0);
        assert(wears(full) && !S.who[!n].undressed);
        play(n, 1); wear(nude, 3); generations[1] ^= 0x100000; run(5);
        assert(w->undressed && press()); finish(0);
        assert(wears(other) && !w->undressed);

        /* a switch while the clothes come off: told, and still undressed for the row */
        u32 told = S.off_failed;
        assert(press()); run(3);
        play(!n, 2); wear(full, 6); run(5);
        assert(!S.doing && S.off_failed == told + 1 && w->undressed);
        request_free(applied);
        play(n, 1); wear(other, 6); generations[1] ^= 0x100000; run(5);
        assert(!w->undressed);                                 /* dressed after all */

        /* loading a dressed save while undressed: its outfit is not held back, the combo undresses. One piece too */
        assert(press()); finish(0);
        generations[1] ^= 0x100000;
        script_dresses(gown, 3);
        assert(has(DRESS, 7) && !w->undressed);
        script_dresses(other, 6);
        assert(wears(other) && press()); finish(0);
        assert(undressed());
        /* a load in the middle of dressing: the new ped is not touched, told, and can be dressed */
        told = S.on_failed;
        assert(press()); run(2);
        generations[1] ^= 0x100000; wear(nude, 3);
        ready((u32[]){ref_of(PLAYER) ^ 0x100000, applied});
        run(5);
        assert(undressed() && w->undressed && S.on_failed == told + 1 && press()); finish(0);
        assert(wears(other));

        /* saved undressed, closed, started again */
        assert(press()); finish(0);
        new_game(n, nude, 3);
        assert(w->undressed && w->count == 5 && press()); finish(0);   /* with the unknown piece */
        assert(wears(other) && !w->undressed);
        /* stored as undressed, but the save loaded is a dressed one, in the listed clothes or in others */
        assert(press()); finish(0);
        new_game(n, full, 6);
        assert(!w->undressed);
        w->undressed = 1; w->left = 0; new_game(n, other, 6);
        assert(!w->undressed);

        /* a press no script handled in time (loading) is told as well */
        buttons(R3); buttons(R3 | UP);
        for (int i = 0; i < 100; i++) buttons(0);
        told = S.off_failed;
        for (int k = 0; k < SAMPLE_CALLS; k++) tick(0);
        assert(S.off_failed == told + 1 && wears(other) && in_use() == 0);
    }
    puts("undress: combo, failures, late changes, quick presses, story outfits, added pieces, switches, loads, restarts");
    return 0;
}
