/* No clothing for PPSA38500 01.003.001: hold R3 and press D-pad Up, and Jason or Lucia takes their clothes off or puts
 * the same clothes back on. Port of ZiZc3's No clothing 2.2 (VI-Patch 1.9.5), written again in C without the character
 * swap branches. It uses only the game's own outfit requests, as its "change one item" function 0x7C1AFA0 does.
 *
 * An outfit request is a record of the pool REQS: capture() fills it from what the ped wears (2 = everything, 0 = the
 * body only), commit() loads it and dresses the ped when it is ready. Undressing keeps a full capture as the way back.
 * Three hooks (stub.asm): the pad manager (pad), the lock call of native PLAYER_PED_ID (tick: script thread, script
 * lock held) and the function that puts a finished request on a ped (guard).
 */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
#define GAME extern __attribute__((visibility("hidden")))
#define AT(p, off, type) (*(type *)((u8 *)(p) + (off)))

struct call { void *data; void (*run)(void *); void (*copy)(void *, const void *); void (*drop)(void *); };
struct item { u32 hash, variation; };

GAME void lock(void *), unlock(void *);
GAME u8 *outfit_of(u32 entity);                                  /* ped component: what the ped wears */
GAME void request_new(u32 *handle, u8 *shared, u32 kind);
GAME void request_free(u32 handle);
GAME u32 capture(u8 *ped, u32 handle, u32 what);
GAME u32 item_add(const struct item *, u32 handle, u32 no_body, u32 body_only);
GAME u32 item_remove(u32 hash, u32 handle);
GAME u32 commit(u32 handle, u32 now, struct call ready, struct call failed);
GAME u32 slot_has(u32 body, u32 slot, u32 tag);
GAME void dress(void *), dress_copy(void *, const void *), drop_request(void *), handle_copy(void *, const void *), nothing(void *);
GAME u8 *PLAYER;                                                 /* the player's ped */
GAME u8 *PEDS;                                                   /* ped pool: +0 first, +8 size of one, +0x20 u32 per ped */
GAME u8 OUTFIT_LOCK[], REQS[];
GAME u32 REQ_COUNT, UI_FLAGS;
GAME u8 *CATEGORIES; GAME u16 CATEGORY_COUNT;                    /* sorted, 0x28 each: +0 hash, +0x20 1 = part of the body */

enum { L2 = 1, R3 = 0x400, UP = 0x1000, UP_BIT = 12 };           /* pad +0x30 */
enum { UI_WHEEL_OR_PAUSE = 0x0C };
enum { EVERYTHING = 2, BODY = 0 };
enum { KIND_OURS = 2, KIND_SCRIPT = 6, KIND_KEPT = 0xA0 };       /* request +0x60; KIND_KEPT + n = the clothes of who[n] */
enum { PRESS_FRAMES = 30, SETTLE_FRAMES = 300, SAMPLE_CALLS = 256, WORN_MAX = 32 };
#define NO_REQUEST 0xFFFFu
#define TAG_LEFT_OUT 0x16962B54u                                 /* slots the game itself leaves out of a capture */

struct who {
    u32 kept;                                                    /* request with the clothes, KIND_KEPT marks it */
    u32 full, least;                                             /* clothes worn before undressing, fewest seen since */
    u32 frame;                                                   /* when */
    u32 script;                                                  /* signature of the outfit scripts put on right after */
};
struct state {                                                   /* zero in a new game */
    u32 frame;                                                   /* +00 pad frames */
    u32 held;                                                    /* +04 buttons in the last frame */
    u32 hide;                                                    /* +08 1 = D-pad Up is hidden from the game until released */
    u32 pressed, handled, pressed_at;                            /* +0C +10 +14 */
    u32 undressed, dressed, refused;                             /* +18 +1C +20 counters */
    u32 blocked, let_through;                                    /* +24 +28 script outfits while undressed */
    u32 bare;                                                    /* +2C the player is undressed and has clothes to put on */
    u32 calls;                                                   /* +30 */
    u32 clothes, worn;                                           /* +34 +38 last look at the player: clothes, all items */
    u32 pad;                                                     /* +3C */
    struct who who[2];                                           /* +40 Jason, +54 Lucia */
    u32 pad2[6];                                                 /* +68 */
    struct { u32 category, item, body; } items[WORN_MAX];        /* +80 what the last look found */
};
_Static_assert(__builtin_offsetof(struct state, bare) == 0x2C && __builtin_offsetof(struct state, who) == 0x40 &&
               __builtin_offsetof(struct state, items) == 0x80 && sizeof(struct state) == 0x200, "vipatch.c NC_* and the console tests read these");
GAME struct state S;

/* ---- pad manager update, once per frame after the pads were read and before the game makes button events of them */
void pad(u8 *p) {
    u32 held = AT(p, 0x30, u32), was = S.held;
    S.frame++;
    S.held = held;
    if (!(held & UP)) S.hide = 0;
    else if (!(was & UP) && (held & R3) && !(held & L2) && !(UI_FLAGS & UI_WHEEL_OR_PAUSE)) {
        S.hide = 1;
        S.pressed_at = S.frame;
        S.pressed++;
    }
    if (!S.hide) return;
    AT(p, 0x30, u32) = held & ~UP;                               /* or the phone would open */
    AT(p, 0x48 + 4 * UP_BIT, float) = 0;
}

/* ---- requests */
static u8 *request(u32 h) {
    u8 *r = REQS + (h & 0xFFFF) * 0x80;
    return (h & 0xFFFF) < REQ_COUNT && AT(r, 0x78, u16) == h >> 16 && AT(r, 0x7A, u8) == 1 ? r : 0;
}
static u8 *kept(int n) {
    u8 *r = S.who[n].kept ? request(S.who[n].kept) : 0;
    return r && AT(r, 0x60, u8) == KIND_KEPT + n && !AT(r, 0x7D, u8) ? r : 0;
}
static void forget(int n) {
    if (kept(n)) request_free(S.who[n].kept);
    S.who[n].kept = 0;
}
static u32 captured(u8 *ped, u32 what) {                         /* a new request with what the ped wears, 0 = no */
    u32 h = NO_REQUEST; u8 shared = 0;
    request_new(&h, &shared, KIND_OURS);
    if (shared || (h & 0xFFFF) == NO_REQUEST) return 0;          /* one the game is still working on, or none free */
    u8 *r = request(h);
    if (r) AT(r, 0x7B, u8) = 1;                                  /* open for changes, as the game does after making one */
    if (r && (capture(ped, h, what) & 0xFF)) return h;
    request_free(h);
    return 0;
}
static int put_on(u8 *ped, u32 h) {                              /* the game frees the request afterwards */
    u32 i = (u32)((u64)(ped - AT(PEDS, 0, u8 *)) / AT(PEDS, 8, u32)) & 0x1FFFF;
    u32 args[2] = { i | (AT(PEDS, 0x20, u32 *)[i] & 0xFFFE0000), h };
    struct call ready = { args, dress, dress_copy, nothing }, failed = { &args[1], drop_request, handle_copy, nothing };
    commit(h, 1, ready, failed);
    u8 *r = request(h);
    return r && AT(r, 0x7D, u8);
}

/* ---- what a ped wears: outfit +0x160 u32 count, +0x168 blocks of three {item *, {hash, variation} *, ...} (0x28 each) */
static u8 **worn(u8 *outfit, u32 i) { return (u8 **)(AT(outfit, 0x168 + i / 3 * 8, u8 *) + i % 3 * 0x28); }
static u32 body_part(u32 category) {
    for (u32 i = 0; i < CATEGORY_COUNT; i++)
        if (AT(CATEGORIES, i * 0x28, u32) == category) return AT(CATEGORIES, i * 0x28 + 0x20, u8);
    return 0;
}
static int is_hair(u32 category) {                               /* joaat: hair, beard, brows, lashes */
    return category == 0x864B03AE || category == 0x44D2709F || category == 0x7C50AD43 || category == 0x83A664E7;
}
static int left_out(u8 *outfit, u8 *item) {
    u32 body = AT(outfit, 0x154, u32) ? AT(*AT(outfit, 0x158, u8 **), 0x184, u8) : 2;
    return slot_has(body, AT(item, 0x50, u32), TAG_LEFT_OUT) & 0xFF;
}
static u32 look(u8 *outfit) {                                    /* fills S.items, returns the number of clothes */
    u32 clothes = 0, n = AT(outfit, 0x160, u32);
    for (u32 i = 0; i < n; i++) {
        u8 **w = worn(outfit, i);
        u32 category = AT(w[0], 0x54, u32), body = body_part(category);
        if (!body && (is_hair(category) || left_out(outfit, w[0]))) body = 0x100;
        clothes += !body;
        if (i < WORN_MAX) { S.items[i].category = category; S.items[i].item = AT(w[1], 0, u32); S.items[i].body = body; }
    }
    S.worn = n;
    return S.clothes = clothes;
}

static int who_is(u8 *ped) {                                     /* model hash: 0 Jason, 1 Lucia, -1 anyone else */
    u8 *model = ped ? AT(ped, 0x20, u8 *) : 0;
    u64 hash = model ? AT(model, 0x60, u64) : 0;
    return hash == 0xFBF1DAE41545B75Dull ? 0 : hash == 0x6B13B6B43F959856ull ? 1 : -1;
}
/* Undressed = the clothes are kept and less than half of what came off is back on. A holster or a bag the game adds
   does not count as dressed, a new outfit from a wardrobe or a script does. */
static int is_bare(int n, u32 clothes) {
    struct who *w = &S.who[n];
    if (!kept(n)) return 0;
    if (clothes < w->least) w->least = clothes;
    return w->full <= w->least || clothes < w->least + (w->full - w->least + 1) / 2;
}

static int undress(u8 *ped, u8 *outfit, int n, u32 clothes) {
    if (!clothes) return 0;
    u32 all = captured(ped, EVERYTHING);
    if (!all) return 0;
    u32 bare = captured(ped, BODY);
    if (!bare) { request_free(all); return 0; }
    u8 *r = request(bare);
    if (n == 1)                                                  /* Lucia: only what is purely body (No clothing 2.2) */
        for (u32 i = AT(r, 0x4C, u32); i--;) {
            struct item it = AT(r, 0x50, struct item *)[i];
            item_remove(it.hash, bare);
            item_add(&it, bare, 0, 1);
        }
    for (u32 i = 0; i < AT(outfit, 0x160, u32); i++) {           /* the haircut stays, also one the game calls clothing */
        u8 **w = worn(outfit, i);
        if (is_hair(AT(w[0], 0x54, u32)) && !left_out(outfit, w[0])) item_add((struct item *)w[1], bare, 0, 0);
    }
    if (!put_on(ped, bare)) { request_free(bare); request_free(all); return 0; }
    forget(n);
    AT(request(all), 0x60, u8) = (u8)(KIND_KEPT + n);
    S.who[n] = (struct who){ .kept = all, .full = clothes, .least = clothes, .frame = S.frame };
    S.undressed++;
    return 1;
}
static int dress_again(u8 *ped, int n) {
    u32 h = S.who[n].kept;
    AT(request(h), 0x60, u8) = KIND_OURS;
    if (!put_on(ped, h)) { AT(request(h), 0x60, u8) = (u8)(KIND_KEPT + n); return 0; }
    S.who[n].kept = 0;
    S.dressed++;
    return 1;
}

/* ---- instead of the lock call in native PLAYER_PED_ID, which scripts call all the time */
void tick(void *script_lock) {
    lock(script_lock);
    int press = S.pressed != S.handled;
    if (!press && ++S.calls % SAMPLE_CALLS) return;
    S.handled = S.pressed;
    if (press && S.frame - S.pressed_at > PRESS_FRAMES) { S.refused++; return; }   /* no script ran for a while (loading) */
    lock(OUTFIT_LOCK);
    u8 *ped = PLAYER;
    int n = who_is(ped), done = 0;
    u8 *outfit = n < 0 ? 0 : outfit_of(AT(ped, 0x9C, u32));
    S.bare = 0;
    if (outfit) {
        u32 clothes = look(outfit);
        int bare = is_bare(n, clothes);
        if (press) done = bare ? dress_again(ped, n) : undress(ped, outfit, n, clothes);
        S.bare = kept(n) && (press ? done : bare);
    }
    S.refused += press && !done;
    unlock(OUTFIT_LOCK);
}

/* ---- a finished request is about to go on a ped (outfit lock held): 1 = leave the ped as it is
   Story scripts put Lucia's outfit back on within a second and try again later (VI-Patch issues #32, #56, #119). While
   she or Jason is undressed, the outfit scripts put on in the first seconds and the one that was taken off stay off;
   any other outfit (a wardrobe, a mission) goes on. */
static u32 signature(u8 *r) {
    u32 s = 0;
    struct item *it = AT(r, 0x50, struct item *);
    for (u32 i = 0; i < AT(r, 0x4C, u32); i++) s += it[i].hash * 31 + it[i].variation;
    return s;
}
int guard(u8 *ped, u8 *r) {
    if (AT(r, 0x60, u8) != KIND_SCRIPT || ped != PLAYER) return 0;
    int n = who_is(ped);
    if (n < 0 || !kept(n)) return 0;
    struct who *w = &S.who[n];
    u32 s = signature(r);
    if (S.frame - w->frame < SETTLE_FRAMES) w->script = s;
    if (s && s != w->script && s != signature(kept(n))) { S.let_through++; return 0; }
    S.blocked++;
    return 1;
}
