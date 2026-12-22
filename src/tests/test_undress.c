#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "undress/undress.c"

/* The shipped No clothing logic against a small model of the game's request pool. It tests the decisions, not the
   game's field offsets. */
struct state S;
u8 *PLAYER, *PEDS, *CATEGORIES, *RECORDS;
void *ITEMS = &ITEMS;
enum { POOL = 8 };                                              /* free for all; two more hold the characters' own outfits */
u8 OUTFIT_LOCK[8], REQS[(POOL + 2) * 0x80];
u32 REQ_COUNT = POOL + 2, UI_FLAGS;
u16 CATEGORY_COUNT = 1, RECORD_COUNT = 2;

enum { HEAD = 1, UNKNOWN = 7, UNKNOWN2, SHIRT = 0xB7174333, PANTS = 0x1D4C528A, SHOES = 0xD7C6BADD, SOCKS = 0x7B420F92, DRESS = 0xE067789F,
       WATCH = 0x7FE84E9E, HAIR = 0x864B03AE, HELMET = 0x119F1244, BAG = 0xA0D27180, VEST = 0x485EE834,
       PACK = 0x51385A91, GROUP = 0x44E21C90 };
enum { LOADS, AT_ONCE, FAILS_AT_ONCE, REFUSED };                /* what the next commit does */
static struct item lists[8][64];
static struct { u32 hash, variation, unused[2], group; } worn_now[48];
static u32 worn_n, applied;
static u8 records[2][0x948], items[48][0x60], outfit[0x400], blocks[16][3 * 0x28], peds[3][0x100], models[2][0x80], pool[0x40], cats[0x28];
static u32 generations[3] = {0, 0x40000, 0x80000};
static int share, next_commit, delay, disk_full, dlc_gone;      /* delay: frames until the game applies a finished request */
static struct item queued[64];
static u32 queued_n, queued_at;
static struct item slot[2][8];                                  /* the game's own current outfit of both, as a save has it */
static u32 slot_n[2], slot_name = SLOT_DEFAULT;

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
        if (what == EVERYTHING || (what == BODY) == (body_part(worn_now[i].hash) != 0)) item_add((struct item *)&worn_now[i], h, 0, 0);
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
    if (!request(applied)) return run(5);                       /* the game's own outfit: on already */
    if (fails) failed(&a[1]); else ready(a);
    run(5 + delay);
}
static int in_use(void) { int n = 0; for (u32 i = 0; i < POOL; i++) n += REQS[i * 0x80 + 0x7A]; return n; }
static void script_dresses(const struct item *l, u32 n) {
    u8 shared; u32 h;
    request_new(&h, &shared, KIND_SCRIPT);
    for (u32 i = 0; i < n; i++) item_add(&l[i], h, 0, 0);
    AT(request(h), 0x7C, u8) = AT(request(h), 0x7D, u8) = 1;
    dress((u32[]){ref_of(PLAYER), h});
    run(5);
}
u8 *item_of(void *items, u32 hash) {                            /* an item hash is its category in this model, GROUP is no item */
    static u8 item[0x20];
    assert(items == ITEMS);
    AT(item, 0x18, u32) = hash;
    return hash == GROUP ? 0 : item;
}
static void own_outfits(void) {                                 /* the current slot of both, second in their lists, as requests of the pool */
    static u32 names[2][8];
    for (int n = 0; n < 2; n++) {
        u8 *r = REQS + (POOL + n) * 0x80;
        AT(r, 0x7A, u8) = 1; AT(r, 0x60, u8) = 1; AT(r, 0x78, u16) = 1; AT(r, 0x4C, u32) = slot_n[n]; AT(r, 0x50, struct item *) = slot[n];
        names[n][0] = 0x3DB5F65A; names[n][1] = 0xFFFF; names[n][4] = SLOT_DEFAULT; names[n][5] = 1u << 16 | (u32)(POOL + n);
        AT(records[n], 0, u32) = n ? 0xD058819F : 0x072B3FF4;
        AT(records[n], 0x10, u32 *) = names[n]; AT(records[n], 0x18, u16) = 2; AT(records[n], 0x20, u32) = slot_name;
    }
}
static void set_slot(int n, const struct item *l, u32 count) { slot_n[n] = count; memcpy(slot[n], l, count * sizeof *l); own_outfits(); }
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
    memset(REQS, 0, sizeof REQS); own_outfits();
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
    PEDS = pool; CATEGORIES = cats; RECORDS = records[0];
    AT(cats, 0, u32) = HEAD; AT(cats, 0x20, u8) = 1;
    AT(pool, 0, u8 *) = peds[0]; AT(pool, 8, u32) = 0x100; AT(pool, 0x20, u32 *) = generations;
    AT(models[0], 0x60, u64) = 0xFBF1DAE41545B75Dull; AT(models[1], 0x60, u64) = 0x6B13B6B43F959856ull;

    /* the table: no name twice, nothing in both lists; what Jason wore on the console (test 22) */
    for (u32 i = 0; i < COUNT_G; i++) assert(!is_fixed(GARMENTS[i]) && !in(GARMENTS, i, GARMENTS[i]));
    for (u32 i = 0; i < COUNT_S; i++) assert(!in(STAYS, i, STAYS[i]));
    static const u32 jason[] = {0xB82D0DBA, 0xB7174333, 0x1D4C528A, 0x7B420F92, 0xD7C6BADD};
    for (u32 i = 0; i < 5; i++) assert(is_garment(jason[i]));
    assert(is_fixed(0x7FE84E9E) && !is_garment(0x5FC29285) && !is_fixed(0x5FC29285));   /* watches; neckwear is neither */
    assert(is_fixed(PACK) && is_fixed(0x9EE0C21A) && !is_garment(PACK));   /* the parachute pack and the loot bag */

    /* the first game ever, with an undressed player and no list: the press puts the game's own outfit on. A helmet is none */
    set_slot(0, full + 2, 3);
    new_game(0, nude, 2);
    assert(press()); finish(0);
    assert(has(SHIRT, 2) && has(SHOES, 4) && S.dressed == 1 && in_use() == 0);
    new_game(0, biker, 4);
    slot_name = 0x1D58649E;                                    /* a current slot that is empty or gone: the default one, as in the game */
    assert(press()); finish(0); slot_name = SLOT_DEFAULT;
    assert(has(SHIRT, 2) && has(HELMET, 1) && has(BAG, 1) && S.who[0].count == 0);
    /* the game knows no outfit either: told, the clothes stay as they are */
    slot_n[0] = 0; new_game(0, nude, 2);
    assert(press()); run(5);
    assert(S.on_failed == 1 && S.dressed == 0 && !S.doing);

    /* more pieces than the list holds: not taken off, and the payload can say why */
    struct item many[PIECES + 1];
    for (u32 i = 0; i < PIECES + 1; i++) many[i] = (struct item){i ? 100 + i : HEAD, 1};
    new_game(0, many, PIECES + 1);                             /* 40 and the head */
    assert(S.ready == READY && S.clothes == PIECES);
    CATEGORY_COUNT = 0; run(2);                                /* the head counts as clothes too */
    assert(S.ready == NOT_NOW + READY);                         /* no garment among them: counted as nothing on */
    many[0].hash = SHIRT; new_game(0, many, PIECES + 1);
    assert(!press() && S.ready == TOO_MANY && S.empty == 1 && S.off_failed == 0);
    CATEGORY_COUNT = 1;

    for (int n = 0; n < 2; n++) {
        memset(S.who, 0, sizeof S.who);
        new_game(n, full, 6);
        struct who *w = &S.who[n];
        assert(!w->count && !w->version && !w->undressed && S.garments == 3 && S.clothes == 3);   /* no list before the first press */

        /* the combo: only a new D-pad Up while R3 is held; everything else reaches the game */
        assert(buttons(UP) == UP && buttons(UP | R3) == (UP | R3) && buttons(0) == 0);
        assert(buttons(R3 | L2) && buttons(R3 | L2 | UP) == (R3 | L2 | UP) && buttons(0) == 0);
        UI_FLAGS = 8; assert(!press()); UI_FLAGS = 0;
        AT(models[n], 0x60, u64) ^= 1; run(2); assert(!press()); AT(models[n], 0x60, u64) ^= 1; run(2);

        /* nothing comes off before the list is on disk; when it never is, the press fails once and the clothes stay */
        disk_full = 1;
        assert(press() && S.doing == STORING && w->count == 3 && w->stored != w->version && !w->undressed && in_use() == 0);
        run(60); assert(wears(full) && !press() && S.off_failed == 0);
        run(STORE_FRAMES);
        assert(wears(full) && !S.doing && !w->undressed && S.off_failed == 1 && S.undressed == 0);
        disk_full = 0; run(2);
        /* the outfit changes while the list waits: the new one is stored */
        disk_full = 1; w->count = 0;
        assert(press()); run(2); wear(other, 6); run(2); disk_full = 0; finish(0);
        assert(undressed() && w->undressed && w->count == 3 && w->list[0].variation == 9);
        assert(press()); finish(0); assert(wears(other) && !w->undressed);
        wear(full, 6); run(3);
        S.off_failed = S.undressed = S.dressed = 0;

        /* off and on, slowly, and the outfit still in memory (commit calls back at once) both ways */
        for (int i = 0; i < 4; i++) {
            next_commit = i & 1 ? AT_ONCE : LOADS;
            assert(press());
            if (i & 1) run(5); else finish(0);
            assert(undressed() && worn_n == 3 && has(WATCH, 5) && in_use() == 0 && S.clothes == 0 && w->undressed && w->count == 3 && w->left == 0);
            next_commit = i & 2 ? AT_ONCE : LOADS;
            assert(press());
            if (i & 2) run(5); else finish(0);
            assert(wears(full) && has(WATCH, 5) && in_use() == 0 && !w->undressed && !S.doing);
        }
        assert(S.undressed == 4 && S.dressed == 4 && S.off_failed == 0 && S.on_failed == 0);

        /* dressing fails in every way: told each time; the next try is the game's own outfit, then the list again */
        set_slot(n, other + 2, 4);
        for (int how = FAILS_AT_ONCE; how <= REFUSED; how++) {
            assert(press()); finish(0);
            u32 told = S.on_failed, by = S.dressed;
            next_commit = how;
            assert(press() && undressed() && w->undressed && in_use() == 0);
            run(3);
            assert(S.on_failed == told + 1 && w->tries == 1);
            assert(press()); finish(0);
            assert(S.dressed == by + 1 && has(SHIRT, 9) && !w->undressed && w->tries == 0 && in_use() == 0);
            wear(full, 6); run(3);
        }
        S.on_failed = S.dressed = 0;
        set_slot(n, full, 0);
        assert(press()); finish(0);
        assert(press()); finish(1);                            /* the load fails later */
        assert(undressed() && w->undressed && in_use() == 0 && S.on_failed == 1 && w->count == 3);
        assert(press()); run(3);                               /* the game's own does not work: the list again */
        assert(undressed() && w->undressed && S.on_failed == 2 && w->tries == 2);
        share = 1; assert(press()); share = 0; run(3);
        assert(undressed() && w->undressed && S.on_failed == 3);
        assert(press()); run(3);
        dlc_gone = 1; assert(press()); finish(0);              /* the game knows none of the pieces: lands without them */
        assert(S.on_failed == 4 && S.doing == PUTTING_ON);
        run(SETTLE_FRAMES); dlc_gone = 0;
        assert(undressed() && w->undressed && S.on_failed == 5 && !S.doing);
        set_slot(n, full + 2, 4);
        assert(press()); finish(0);
        assert(wears(full) && !w->undressed && S.off_failed == 0 && S.dressed == 1);

        /* the way back through the slot takes nothing off that is worn on top, and doubles nothing (S2) */
        assert(press()); finish(0);
        { static const struct item geared[] = {{HEAD, 1}, {HAIR, 5}, {WATCH, 7}, {VEST, 1}, {HELMET, 1}, {BAG, 1}};
          wear(geared, 6); run(5); }
        w->tries = 1; assert(press()); finish(0);
        assert(has(SHIRT, 2) && has(PANTS, 3) && has(SHOES, 4) && has(WATCH, 7) && has(VEST, 1) && has(HELMET, 1) && has(BAG, 1) && worn_n == 9);
        assert(!w->undressed && in_use() == 0);
        wear(full, 6); run(5);

        /* the parachute pack stays on, is not in the list, and is there once after dressing */
        { static const struct item jump[] = {{HEAD, 1}, {HAIR, 5}, {SHIRT, 2}, {PANTS, 3}, {SHOES, 4}, {WATCH, 5}, {PACK, 1}};
          wear(jump, 7); run(5);
          assert(S.clothes == 3 && press()); finish(0);
          assert(undressed() && has(PACK, 1) && has(WATCH, 5) && worn_n == 4 && w->count == 3);
          assert(press()); finish(0);
          assert(wears(full) && has(PACK, 1) && worn_n == 7);
          wear(full, 6); run(5); }

        /* without a press: dressing failed once, then it is tried again after five seconds */
        assert(press()); finish(0);
        run(3 * AUTO_FRAMES);
        assert(undressed() && w->undressed && S.by_itself == 0);   /* the ped we undressed is left alone */
        assert(press()); finish(1);
        assert(undressed() && S.by_itself == 0);
        run(AUTO_FRAMES + 5); finish(0);
        assert(wears(full) && !w->undressed && S.by_itself == 1);
        S.by_itself = 0;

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
        u32 landed = S.undressed;
        delay = 240;
        assert(press()); run(3); ready((u32[]){ref_of(PLAYER), applied}); run(200);
        assert(wears(full) && S.doing == TAKING_OFF && w->undressed && !press());
        delay = 0; { struct item q[64]; u32 qn = queued_n; memcpy(q, queued, sizeof q); u32 blocked = S.blocked;
            script_dresses(full, 6); assert(S.blocked == blocked + 1); memcpy(queued, q, sizeof q); queued_n = qn; }
        delay = 240; run(60);
        assert(undressed() && w->undressed && !S.doing && S.undressed == landed + 1);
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
        memset(REQS, 0, sizeof REQS); own_outfits(); S.lost = 1; run(5);
        assert(!S.doing && wears(full));

        /* in the first seconds the clothes that came off stay off; another outfit goes on at once, later that one too */
        S.blocked = S.let_through = 0;
        assert(press()); finish(0);
        script_dresses(full, 6);
        assert(undressed() && w->undressed && S.blocked == 1);
        script_dresses(gown, 3);                               /* a one-piece mission outfit, a second after the press */
        assert(has(DRESS, 7) && !w->undressed && S.let_through == 1);
        wear(full, 6); run(5);
        assert(press()); finish(0);
        run(2 * STORY_FRAMES);
        script_dresses(full, 6);
        assert(wears(full) && !w->undressed && S.blocked == 1 && S.let_through == 2);
        /* a mission outfit while our request still loads: ours must not take it off again */
        assert(press()); run(3);
        script_dresses(gown, 3);
        ready((u32[]){ref_of(PLAYER), applied}); run(5);
        assert(has(DRESS, 7) && !w->undressed && !S.doing && in_use() == 0);
        wear(full, 6); run(5);
        /* the pieces of the list as one group item, as the game writes complete outfits */
        assert(press()); finish(0);
        for (u32 i = 0; i < w->count; i++) w->list[i].group = GROUP;
        script_dresses((struct item[]){{HEAD, 1}, {GROUP, 0}}, 2);
        assert(undressed() && w->undressed);
        for (u32 i = 0; i < w->count; i++) w->list[i].group = 0;
        assert(press()); finish(0);
        assert(wears(full));

        /* a script reads the clothes of somebody undressed, to keep them as an outfit: it gets the list as well */
        for (u32 what = 0; what <= 2; what++) {
            u8 shared; u32 h;
            if (!what) { assert(press()); finish(0); continue; }
            request_new(&h, &shared, KIND_SCRIPT); AT(request(h), 0x7B, u8) = 1;
            assert(script_capture(PLAYER, h, what) == 1);
            u32 found = 0;
            struct item *l = AT(request(h), 0x50, struct item *);
            for (u32 i = 0; i < AT(request(h), 0x4C, u32); i++) found += l[i].hash == SHIRT || l[i].hash == PANTS || l[i].hash == SHOES;
            assert(found == 3);
            request_free(h);
        }
        assert(press()); finish(0);
        { u8 shared; u32 h; request_new(&h, &shared, KIND_SCRIPT); AT(request(h), 0x7B, u8) = 1;
          wear(gown, 3); assert(script_capture(PLAYER, h, 2) == 1 && AT(request(h), 0x4C, u32) == 3); request_free(h); }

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
        assert(!w->undressed && w->count == 1 && has(DRESS, 7));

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
            script_dresses(nude, 6);                           /* two unknown pieces at once, from a script (R1) */
            assert(w->undressed && w->version == version && SAME(list, w->list));
            assert(press()); finish(0);
            for (u32 i = 2; i < outfits[o].n; i++) assert(!is_garment(outfits[o].l[i].hash) || has(outfits[o].l[i].hash, outfits[o].l[i].variation));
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
        assert(w->undressed && S.by_itself == 0);
        set_slot(n, other + 2, 4);
        assert(S.hold == 1u << n);
        run(AUTO_FRAMES); finish(0);                           /* another ped than the one we undressed: dressed by itself */
        assert(wears(other) && !w->undressed && S.by_itself == 1);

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
        wear(other, 6); run(5);
        assert(press()); finish(0);
        new_game(n, nude, 3);
        assert(w->undressed && w->count == 3 && w->tries == 1);
        run(AUTO_FRAMES); finish(0);                           /* the save's own outfit, not a list from another save */
        assert(has(SHIRT, 9) && has(UNKNOWN, 1) && !w->undressed && S.by_itself == 1);
        assert(press()); finish(0);
        slot_n[n] = 0; new_game(n, nude, 3);                   /* the game has none: the list */
        run(AUTO_FRAMES + 5);
        assert(S.on_failed == 1 && w->undressed);
        run(AUTO_FRAMES); finish(0);
        assert(has(SHIRT, 9) && !w->undressed && S.by_itself == 2);
        /* neither works: three tries, then only the press */
        wear(other, 6); run(5); assert(press()); finish(0);
        dlc_gone = 1; new_game(n, nude, 3);
        for (int i = 0; i < 6; i++) { run(AUTO_FRAMES + SETTLE_FRAMES + 10); if (request(S.flight)) finish(0); }
        assert(w->tries == TRIES && S.by_itself == TRIES - 1 && w->undressed && in_use() == 0);
        dlc_gone = 0; set_slot(n, other + 2, 4);
        assert(press()); finish(0);
        assert(wears(other) && !w->undressed);
        /* a one-piece outfit on the ped of a loaded save (R3): dressed */
        assert(press()); finish(0);
        new_game(n, gown, 3);
        assert(!w->undressed && press()); finish(0);
        assert(w->count == 1 && press()); finish(0);
        assert(has(DRESS, 7));
        wear(other, 6); run(5);

        /* S1: hold is only who is undressed in a ped of this game that still exists */
        assert(!S.hold && press()); finish(0);
        assert(S.hold == 1u << n);
        play(!n, 2); wear(full, 6); run(5);
        assert(S.hold == 1u << n);                             /* the other character is played, the ped is still there */
        generations[1] ^= 0x100000; run(5);
        assert(!S.hold && w->undressed);                       /* the ped is gone */
        new_game(!n, full, 6);
        assert(!S.hold && w->undressed && !S.who[!n].undressed);   /* only the file says so: another game, the other character */
        new_game(n, other, 6);
        assert(!S.hold && !w->undressed);

        /* the row goes off: whoever is undressed is dressed without a press, and nobody undresses any more */
        assert(press()); finish(0);
        S.by_itself = 0; S.closing = 1;
        run(AUTO_FRAMES + 5); finish(0);
        assert(wears(other) && !w->undressed && !S.doing && S.by_itself == 1);
        assert(!press() && wears(other));
        S.closing = 0; run(2);
        assert(press()); run(1); S.closing = 1; finish(0);     /* asked for in the middle of a press */
        run(AUTO_FRAMES + 5); finish(0);
        assert(wears(other) && !w->undressed);
        S.closing = 0; run(2);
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
    puts("undress: table, combo, failures, late changes, quick presses, other outfits, captures, added pieces, switches, loads, restarts, row off");
    return 0;
}
