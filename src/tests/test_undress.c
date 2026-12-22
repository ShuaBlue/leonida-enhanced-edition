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

enum { HEAD = 1, SHIRT, PANTS, SHOES, HAIR = 0x864B03AE };
static struct item lists[8][64], worn_now[40];
static u32 worn_n, applied;
static u8 items[40][0x60], outfit[0x400], blocks[16][3 * 0x28], peds[2][0x100], model[0x100], pool[0x40], cats[0x28];
static u8 *const ped = peds[1];
static u32 generations[2] = {0, 0x40000};
static int share, busy, depth;

static void wear(const struct item *l, u32 n) {
    assert(n <= 40);
    memmove(worn_now, l, n * sizeof *l);
    worn_n = n;
    AT(outfit, 0x160, u32) = n;
    for (u32 i = 0; i < n; i++) {
        AT(items[i], 0x54, u32) = worn_now[i].hash;            /* item hash = category in this model */
        AT(outfit, 0x168 + i / 3 * 8, u8 *) = blocks[i / 3];
        AT(blocks[i / 3], i % 3 * 0x28, u8 *) = items[i];
        AT(blocks[i / 3], i % 3 * 0x28 + 8, struct item *) = &worn_now[i];
    }
}
void lock(void *l) { (void)l; depth++; }
void unlock(void *l) { (void)l; depth--; }
u8 *outfit_of(u32 e) { return e == 7 ? outfit : 0; }
void request_new(u32 *h, u8 *shared, u32 kind) {
    *h = NO_REQUEST; *shared = (u8)share;
    if (share) { *h = 1u << 16; return; }                      /* one the game is still working on */
    for (u32 i = 0; i < REQ_COUNT; i++) {
        u8 *r = REQS + i * 0x80;
        if (AT(r, 0x7A, u8)) continue;
        *h = ++AT(r, 0x78, u16) << 16 | i;
        AT(r, 0x7A, u8) = 1; AT(r, 0x60, u8) = (u8)kind; AT(r, 0x4C, u32) = 0; AT(r, 0x50, struct item *) = lists[i];
        AT(r, 0x7B, u8) = AT(r, 0x7D, u8) = 0;
        return;
    }
}
void request_free(u32 h) { assert(request(h)); AT(request(h), 0x7A, u8) = 0; }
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
    for (u32 i = 0; i < AT(r, 0x4C, u32); i++) if (l[i].hash == it->hash) return 0;
    l[AT(r, 0x4C, u32)++] = *it;
    return 1;
}
u32 capture(u8 *p, u32 h, u32 what) {
    assert(p == ped && AT(request(h), 0x7B, u8) == 1);
    for (u32 i = 0; i < worn_n; i++) if (what == EVERYTHING || body_part(worn_now[i].hash)) item_add(&worn_now[i], h, 0, 0);
    return 1;
}
u32 commit(u32 h, u32 now, struct call ready, struct call failed) {
    u32 *a = ready.data;
    assert(now == 1 && a[0] == 0x40001 && a[1] == h && *(u32 *)failed.data == h);
    if (busy) return 0;
    AT(request(h), 0x7D, u8) = 1;
    applied = h;
    return 1;
}
u32 slot_has(u32 body, u32 slot, u32 tag) { (void)body; (void)slot; (void)tag; return 0; }
void dress(void *p) { (void)p; }
void dress_copy(void *a, const void *b) { (void)a; (void)b; }
void drop_request(void *p) { (void)p; }
void handle_copy(void *a, const void *b) { (void)a; (void)b; }
void nothing(void *p) { (void)p; }

static void finish(void) {                                     /* the request is ready: on the ped, then freed */
    u8 *r = request(applied);
    if (!guard(ped, r)) wear(AT(r, 0x50, struct item *), AT(r, 0x4C, u32));
    request_free(applied);
    for (int i = 0; i < SAMPLE_CALLS; i++) { tick(0); depth = 0; }
}
static u32 buttons(u32 held) {
    u8 p[0x100] = {0};
    AT(p, 0x30, u32) = held; AT(p, 0x78, float) = held & UP ? 1 : 0;
    pad(p);
    assert((AT(p, 0x78, float) != 0) == !!(AT(p, 0x30, u32) & UP));
    return AT(p, 0x30, u32);
}
static void press(void) {
    assert(buttons(R3) == R3 && buttons(R3 | UP) == R3 && buttons(R3 | UP) == R3 && buttons(UP) == 0 && buttons(0) == 0);
    tick(0); depth = 0;
}
static int in_use(void) { int n = 0; for (u32 i = 0; i < REQ_COUNT; i++) n += REQS[i * 0x80 + 0x7A]; return n; }
static void script_dresses(const struct item *l, u32 n) {
    u8 shared; u32 h;
    request_new(&h, &shared, KIND_SCRIPT);
    for (u32 i = 0; i < n; i++) item_add(&l[i], h, 0, 0);
    applied = h;
    finish();
}

int main(void) {
    static const struct item full[] = {{HEAD, 1}, {HAIR, 5}, {SHIRT, 2}, {PANTS, 3}, {SHOES, 4}};
    static const struct item other[] = {{HEAD, 1}, {HAIR, 5}, {SHIRT, 9}, {PANTS, 9}, {SHOES, 9}};
    static const struct item hat[] = {{99, 1}};
    PLAYER = ped; PEDS = pool; CATEGORIES = cats;
    AT(cats, 0, u32) = HEAD; AT(cats, 0x20, u8) = 1;
    AT(pool, 0, u8 *) = peds[0]; AT(pool, 8, u32) = 0x100; AT(pool, 0x20, u32 *) = generations;
    AT(ped, 0x20, u8 *) = model; AT(ped, 0x9C, u32) = 7;

    /* the combo: only a new D-pad Up while R3 is held; without it the game sees every button */
    assert(buttons(UP) == UP && buttons(UP | R3) == (UP | R3) && buttons(0) == 0 && S.pressed == 0);
    assert(buttons(R3 | L2) && buttons(R3 | L2 | UP) == (R3 | L2 | UP) && buttons(0) == 0 && S.pressed == 0);
    UI_FLAGS = 8;
    assert(buttons(R3) && buttons(R3 | UP) == (R3 | UP) && buttons(0) == 0 && S.pressed == 0);
    UI_FLAGS = 0;

    /* anyone but Jason and Lucia */
    wear(full, 5);
    AT(model, 0x60, u64) = 0x95460BFDB3907738ull;
    press();
    assert(S.refused == 1 && in_use() == 0);

    for (int n = 0; n < 2; n++) {
        AT(model, 0x60, u64) = n ? 0x6B13B6B43F959856ull : 0xFBF1DAE41545B75Dull;
        wear(full, 5);
        press();
        assert(S.bare == 1 && in_use() == 2);
        finish();                                              /* body and haircut only */
        assert(worn_n == 2 && worn_now[0].hash + worn_now[1].hash == HEAD + (u32)HAIR && in_use() == 1);
        assert(S.clothes == 0 && S.bare == 1);
        script_dresses(other, 5);                              /* the story puts an outfit on right away: kept off, */
        assert(worn_n == 2 && S.bare == 1);
        for (int i = 0; i < 2 * SETTLE_FRAMES; i++) buttons(0);
        script_dresses(other, 5);                              /* also later, */
        script_dresses(full, 5);                               /* and so is the one taken off */
        assert(worn_n == 2 && S.blocked == 3u * (n + 1));
        press();
        finish();                                              /* the same clothes again */
        assert(worn_n == 5 && worn_now[0].variation + worn_now[1].variation + worn_now[2].variation == 8 && in_use() == 0);
        assert(S.bare == 0 && S.dressed == 2u * n + 1);

        press(); finish();
        for (int i = 0; i < 2 * SETTLE_FRAMES; i++) buttons(0);
        script_dresses(other, 5);                              /* a wardrobe outfit goes on; the next press takes it off */
        assert(worn_n == 5 && S.bare == 0 && S.let_through == (u32)n + 1);
        press(); finish();
        assert(worn_n == 2 && in_use() == 1);
        press(); finish();
        assert(worn_n == 5 && worn_now[2].variation == 9 && in_use() == 0 && S.dressed == 2u * (n + 1));
    }

    /* a hat the game adds is not "dressed": the clothes come back, not lost */
    press(); finish();
    wear((struct item[]){{HEAD, 1}, {HAIR, 5}, hat[0]}, 3);
    press(); finish();
    assert(worn_n == 5 && in_use() == 0);

    /* nothing is left behind when the game has no request or does not take one */
    u32 refused = S.refused;
    share = 1; press(); share = 0;
    busy = 1; press(); busy = 0;
    assert(S.refused == refused + 2 && in_use() == 0 && worn_n == 5);

    /* a press no script handled in time (loading) is dropped */
    buttons(R3); buttons(R3 | UP);
    for (int i = 0; i < 100; i++) buttons(0);
    tick(0);
    assert(S.refused == refused + 3 && in_use() == 0);
    puts("undress: combo, both players, story and wardrobe outfits, failures");
    return 0;
}
