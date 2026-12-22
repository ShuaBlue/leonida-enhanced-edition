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

enum { HEAD = 1, SHIRT, PANTS, SHOES, WATCH, HOLSTER, HAIR = 0x864B03AE };
enum { LOADS, AT_ONCE, FAILS_AT_ONCE, REFUSED };                /* what the next commit does */
static struct item lists[8][64];
static struct { u32 hash, variation, unused[2], group; } worn_now[40];
static u32 worn_n, applied;
static u8 items[40][0x60], outfit[0x400], blocks[16][3 * 0x28], peds[3][0x100], models[2][0x80], pool[0x40], cats[0x28];
static u32 generations[3] = {0, 0x40000, 0x80000};
static int share, next_commit, slow;

static void wear(const struct item *l, u32 n) {
    struct item in[40];
    assert(n <= 40);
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
    item_add(&(struct item){hash, variation}, *h, no_body, body_only);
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
    if (AT(r, 0x7D, u8) && a[0] == ref_of(PLAYER) && !guard(PLAYER, r)) wear(AT(r, 0x50, struct item *), AT(r, 0x4C, u32));
    request_free(a[1]);
}
void dress_copy(void *a, const void *b) { (void)a; (void)b; }
void drop_request(void *p) { request_free(*(u32 *)p); }
void handle_copy(void *a, const void *b) { (void)a; (void)b; }
void nothing(void *p) { (void)p; }

static void store(void) { for (int n = 0; n < 2; n++) S.who[n].stored = S.who[n].version; }   /* the payload */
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
static void finish(int fails) {                                /* the load ends */
    u32 a[2] = {ref_of(PLAYER), applied};
    if (fails) failed(&a[1]); else ready(a);
    run(slow ? 1 : SETTLE_FRAMES + 5);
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
static const struct item nude[] = {{HEAD, 1}, {HAIR, 5}, {HOLSTER, 1}};
static int wears(const struct item *l) { return worn_n >= 6 && has(SHIRT, l[2].variation) && has(PANTS, l[3].variation) && has(SHOES, l[4].variation); }
static int undressed(void) { return !has(SHIRT, 2) && !has(PANTS, 3) && !has(SHIRT, 9) && has(HEAD, 1) && has(HAIR, 5); }

static void new_game(int n, const struct item *l, u32 count) { /* a fresh process; the payload puts the stored lists in */
    struct who kept[2];
    memcpy(kept, S.who, sizeof kept);
    memset(&S, 0, sizeof S);
    memset(REQS, 0, sizeof REQS);
    for (int i = 0; i < 2; i++) {
        S.who[i].count = kept[i].count; S.who[i].least = kept[i].least;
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

    /* the first game ever, with an undressed player: the game keeps the button, the payload can say why */
    new_game(0, nude, 2);
    assert(!press() && S.empty == 1 && S.pressed == 0 && S.refused == 0);

    for (int n = 0; n < 2; n++) {
        new_game(n, full, 6);
        struct who *w = &S.who[n];
        assert(w->dressed && w->count == 4 && !w->bare);

        /* the combo: only a new D-pad Up while R3 is held; everything else reaches the game */
        assert(buttons(UP) == UP && buttons(UP | R3) == (UP | R3) && buttons(0) == 0);
        assert(buttons(R3 | L2) && buttons(R3 | L2 | UP) == (R3 | L2 | UP) && buttons(0) == 0);
        UI_FLAGS = 8; assert(!press()); UI_FLAGS = 0;
        AT(models[n], 0x60, u64) ^= 1; run(2); assert(!press()); AT(models[n], 0x60, u64) ^= 1; run(2);
        w->stored--; for (int i = 0; i < SAMPLE_CALLS; i++) tick(0);
        assert(!press() && S.pressed == 0);                    /* clothes not on disk yet */
        run(2);

        /* off and on, slowly, and the outfit still in memory (commit calls back at once) both ways */
        for (int i = 0; i < 4; i++) {
            next_commit = i & 1 ? AT_ONCE : LOADS;
            assert(press() && w->bare);
            if (i & 1) run(SETTLE_FRAMES + 5); else finish(0);
            assert(undressed() && worn_n == 2 && in_use() == 0 && S.clothes == 0 && w->bare && w->count == 4);
            next_commit = i & 2 ? AT_ONCE : LOADS;
            assert(press());
            if (i & 2) run(5); else finish(0);
            assert(wears(full) && has(WATCH, 5) && in_use() == 0 && w->dressed && !w->bare);
        }
        assert(S.undressed == 4 && S.dressed == 4 && S.refused == 0);

        /* dressing fails in every way: still undressed, still able to dress */
        assert(press()); finish(0);
        for (int how = FAILS_AT_ONCE; how <= REFUSED; how++) {
            next_commit = how;
            assert(press() && undressed() && w->bare && in_use() == 0);
            run(3);
        }
        assert(press()); finish(1);                            /* the load fails later */
        assert(undressed() && w->bare && in_use() == 0 && S.failed == 2 && w->count == 4);
        share = 1; assert(press()); share = 0; run(3);
        assert(undressed() && w->bare && S.refused == 3);
        assert(press()); finish(0);
        assert(wears(full) && w->dressed);

        /* undressing fails: nothing changes, and the next press works */
        next_commit = FAILS_AT_ONCE; assert(press()); run(3);
        assert(wears(full) && w->dressed && in_use() == 0);
        assert(press()); finish(1);
        assert(wears(full) && w->dressed && !w->bare);

        /* two quick presses: the second goes to the game while the first is loading */
        slow = 1;
        assert(press()); run(1);
        assert(!press() && in_use() == 1);
        finish(0);
        assert(undressed() && press()); run(1);
        assert(!press());
        finish(0);
        assert(wears(full) && in_use() == 0 && w->dressed);
        slow = 0;

        /* a load that never ends does not block the combo for good */
        assert(press()); run(5);
        AT(request(applied), 0x7A, u8) = 1; assert(!press());
        run(LOAD_FRAMES);
        assert(press()); request_free(S.flight); run(SETTLE_FRAMES); wear(full, 6); memset(REQS, 0, sizeof REQS); run(5);
        assert(w->dressed);

        /* the story's outfit stays off, another one goes on, and afterwards the story's goes on again */
        assert(press()); finish(0);
        memset(&S.landed, 0, 4); S.landed = S.frame;
        script_dresses(full, 6);
        assert(undressed() && S.blocked == 1 && S.blocked_late == 0);
        run(2 * STORY_FRAMES);
        script_dresses(full, 6);
        assert(undressed() && S.blocked == 2 && S.blocked_late == 1);
        script_dresses(other, 6);
        assert(wears(other) && w->dressed && !w->kept_off && S.let_through == 1);
        script_dresses(full, 6);
        assert(wears(full) && S.blocked == 2);
        script_dresses(other, 6);
        assert(press()); finish(0);
        assert(press()); finish(0);
        assert(wears(other));                                  /* the latest outfit is the one that comes back */
        script_dresses(full, 6);

        /* a holster while undressed does not replace the clothes */
        assert(press()); finish(0);
        wear(nude, 3); run(5);
        assert(w->bare && press()); finish(0);
        assert(wears(full) && has(HOLSTER, 1));
        wear(full, 6); run(5);

        /* a character switch while undressed, and back to a new ped of the first one, undressed or dressed */
        assert(press()); finish(0);
        play(!n, 2); wear(other, 6); run(5);
        assert(S.who[!n].dressed && S.who[!n].count == 4 && w->bare);
        assert(press()); finish(0);
        assert(press()); finish(0);
        assert(wears(other));
        play(n, 1); wear(nude, 3); generations[1] ^= 0x100000; run(5);
        assert(w->bare && !w->kept_off && press()); finish(0);
        assert(wears(full));

        /* loading a dressed save while undressed: its outfit is not held back, the combo undresses */
        assert(press()); finish(0);
        generations[1] ^= 0x100000;
        script_dresses(other, 6);
        assert(wears(other) && w->dressed && S.blocked == 2);
        assert(press()); finish(0);
        assert(undressed());
        /* a load in the middle of dressing: the new ped is not touched, and can be dressed */
        assert(press());
        generations[1] ^= 0x100000; wear(nude, 3);
        ready((u32[]){ref_of(PLAYER) ^ 0x100000, applied});
        run(5);
        assert(undressed() && w->bare && press()); finish(0);
        assert(wears(other));

        /* saved undressed, closed, started again */
        assert(press()); finish(0);
        new_game(n, nude, 3);
        assert(w->bare && w->count == 5 && press()); finish(0);   /* with the holster */
        assert(wears(other) && w->dressed);

        /* a press no script handled in time (loading) is dropped */
        buttons(R3); buttons(R3 | UP);
        for (int i = 0; i < 100; i++) buttons(0);
        u32 refused = S.refused;
        tick(0);
        assert(S.refused == refused + 1 && wears(other) && in_use() == 0);
    }
    puts("undress: combo, failures, quick presses, story outfits, switches, loads, restarts");
    return 0;
}
