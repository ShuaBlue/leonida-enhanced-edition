/* No clothing for PPSA38500 01.003.001: hold R3 and press D-pad Up, and Jason or Lucia takes their clothes off or puts
 * the same clothes back on. Port of ZiZc3's No clothing 2.2 (VI-Patch 1.9.5), written again in C without the character
 * swap branches. It uses only the game's own outfit requests, as its "change one item" function 0x7C1AFA0 does.
 *
 * An outfit request is a record of the pool REQS: capture() fills it from what the ped wears (2 = everything, 0 = the
 * body only), commit() loads it and dresses the ped when it is ready. The game owns a request from then on and may drop it, so
 * the way back is never a request: who[n].list holds the clothes each character wore last, the payload keeps it on disk
 * (vipatch.c nc_tick), and nothing comes off before it is stored. It outlives a failed load, a new ped and a new game.
 * Three hooks (stub.asm): the pad manager (pad), the lock call of native PLAYER_PED_ID (tick: script thread, script
 * lock held) and the function that puts a finished request on a ped (guard).
 */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
#define GAME extern __attribute__((visibility("hidden")))
#define AT(p, off, type) (*(type *)((u8 *)(p) + (off)))

struct call { void *data; void (*run)(void *); void (*copy)(void *, const void *); void (*drop)(void *); };
struct item { u32 hash, variation; };
struct piece { u32 hash, variation, group; };                    /* one worn item, as a capture reads it */

GAME void lock(void *), unlock(void *);
GAME u8 *outfit_of(u32 entity);                                  /* ped component: what the ped wears */
GAME void request_new(u32 *handle, u8 *shared, u32 kind);
GAME void request_free(u32 handle);
GAME u32 capture(u8 *ped, u32 handle, u32 what);
GAME void capture_item(u32 *handle, u32 body, u32 group, u32 hash, u32 variation, u32 *groups_done, u32 no_body, u32 body_only);
GAME u32 item_add(const struct item *, u32 handle, u32 no_body, u32 body_only);
GAME u32 item_remove(u32 hash, u32 handle);
GAME u32 commit(u32 handle, u32 now, struct call ready, struct call failed);
GAME u32 slot_has(u32 body, u32 slot, u32 tag);
GAME void dress(void *), dress_copy(void *, const void *), drop_request(void *), handle_copy(void *, const void *), nothing(void *);
GAME u8 *PLAYER;                                                 /* the player's ped */
GAME u8 *PEDS;                                                   /* ped pool: +0 first, +8 size of one, +0x20 u32 per ped */
GAME u8 OUTFIT_LOCK[], REQS[];
GAME u32 REQ_COUNT, UI_FLAGS;
GAME u8 *CATEGORIES; GAME u16 CATEGORY_COUNT;                    /* 0x28 each: +0 hash, +0x20 not 0 = part of the body */

enum { L2 = 1, R3 = 0x400, UP = 0x1000, UP_BIT = 12 };           /* pad +0x30 */
enum { UI_WHEEL_OR_PAUSE = 0x0C };
enum { EVERYTHING = 2, BODY = 0 };
enum { KIND_OURS = 2, KIND_SCRIPT = 6 };                         /* request +0x60 */
enum { PRESS_FRAMES = 30, STORY_FRAMES = 180, SETTLE_FRAMES = 120, LOAD_FRAMES = 900, SAMPLE_CALLS = 64 };
enum { PIECES = 40, WORN_MAX = 32 };
enum { NOT_NOW = 0, READY = 1, NOTHING_KEPT = 2 };
#define NO_REQUEST 0xFFFFu
#define TAG_LEFT_OUT 0x16962B54u                                 /* slots the game itself leaves out of a capture */

struct who {
    volatile u32 version, stored;                                /* +00 +04 list: odd while it changes; the one on disk */
    u32 count;                                                   /* +08 pieces in the list */
    u32 least;                                                   /* +0C clothes undressing leaves on: fewest seen (stored) */
    u32 ped;                                                     /* +10 the ped the fields below are about */
    u32 dressed;                                                 /* +14 1 = the list follows what the ped wears */
    u32 bare;                                                    /* +18 1 = undressed, with clothes to put on */
    u32 kept_off;                                                /* +1C 1 = undressed by us: scripts do not dress the ped */
    u32 frame;                                                   /* +20 when */
    u32 script;                                                  /* +24 signature of the outfit scripts put on right after */
    struct piece list[PIECES];                                   /* +28 */
};
struct state {                                                   /* zero in a new game */
    volatile u32 frame;                                          /* +00 pad frames */
    u32 held;                                                    /* +04 buttons in the last frame */
    u32 hide;                                                    /* +08 1 = D-pad Up is hidden from the game until released */
    volatile u32 pressed, handled, pressed_at;                   /* +0C +10 +14 */
    u32 undressed, dressed, refused;                             /* +18 +1C +20 counters */
    u32 blocked, let_through;                                    /* +24 +28 script outfits while undressed */
    volatile u32 ready, ticked;                                  /* +2C what a press would do now, +30 frame of the last call */
    u32 calls;                                                   /* +34 */
    u32 clothes, worn;                                           /* +38 +3C last look at the player: clothes, all items */
    volatile u32 loaded;                                         /* +40 the payload has put the stored lists in */
    volatile u32 empty;                                          /* +44 presses with nothing to put back on */
    u32 flight, flight_at;                                       /* +48 +4C our request the game still works on, since */
    u32 committing, early;                                       /* +50 +54 request inside commit(), its callback came already */
    u32 failed;                                                  /* +58 loads that failed */
    u32 blocked_late;                                            /* +5C script outfits kept off after the first seconds */
    u32 landed;                                                  /* +60 frame a request of ours was through */
    u32 pad[7];
    struct { u32 category, item, body; } items[WORN_MAX];        /* +80 what the last look found */
    struct who who[2];                                           /* +200 Jason, +408 Lucia */
};
_Static_assert(__builtin_offsetof(struct who, list) == 0x28 && sizeof(struct who) == 0x208 &&
               __builtin_offsetof(struct state, loaded) == 0x40 && __builtin_offsetof(struct state, blocked_late) == 0x5C &&
               __builtin_offsetof(struct state, items) == 0x80 && __builtin_offsetof(struct state, who) == 0x200 &&
               sizeof(struct state) == 0x610, "vipatch.c struct ncst and the console tests read these");
GAME struct state S;

/* ---- pad manager update, once per frame after the pads were read and before the game makes button events of them.
   Up is hidden only when the press will be used; else the game gets it as always. */
void pad(u8 *p) {
    u32 held = AT(p, 0x30, u32), was = S.held;
    S.frame++;
    S.held = held;
    if (!(held & UP)) S.hide = 0;
    else if (!(was & UP) && (held & R3) && !(held & L2) && !(UI_FLAGS & UI_WHEEL_OR_PAUSE) &&
             S.frame - S.ticked <= PRESS_FRAMES) {
        if (S.ready == READY) {
            S.hide = 1;
            S.pressed_at = S.frame;
            S.pressed++;
        } else if (S.ready == NOTHING_KEPT) S.empty++;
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
static u32 captured(u8 *ped, u32 what) {                         /* a new request with what the ped wears, 0 = no */
    u32 h = NO_REQUEST; u8 shared = 0;
    request_new(&h, &shared, KIND_OURS);
    if (shared || (h & 0xFFFF) == NO_REQUEST) return 0;          /* one the game is still working on, or none free */
    u8 *r = request(h);
    if (r) AT(r, 0x7B, u8) = 1;                                  /* open for changes, as the game does after making one */
    if (r && (capture(ped, h, what) & 0xFF)) return h;
    if (r) request_free(h);
    return 0;
}
static u32 ref_of(u8 *ped) {                                     /* index and generation of a ped */
    u32 i = (u32)((u64)(ped - AT(PEDS, 0, u8 *)) / AT(PEDS, 8, u32)) & 0x1FFFF;
    return i | (AT(PEDS, 0x20, u32 *)[i] & 0xFFFE0000);
}
/* commit() 0x5B3F720 marks a request as loading (+0x7D) only after it has started the load, and an outfit that is still in
   memory is ready at once: the callback then runs inside commit(), and the game's own (dress) would refuse the unmarked
   request and free it. So ready() only notes that and put_on() dresses the ped when commit() is back. */
static void ready(void *args) {
    lock(OUTFIT_LOCK);
    if (S.committing == AT(args, 4, u32)) S.early = 1; else dress(args);
    unlock(OUTFIT_LOCK);
}
static void failed(void *handle) {
    lock(OUTFIT_LOCK);
    S.failed++;
    drop_request(handle);
    unlock(OUTFIT_LOCK);
}
static int put_on(u8 *ped, u32 h) {                              /* 1 = the game has the request; it frees it afterwards */
    u32 args[2] = { ref_of(ped), h };
    struct call on = { args, ready, dress_copy, nothing }, off = { &args[1], failed, handle_copy, nothing };
    S.early = 0;
    S.committing = h;
    commit(h, 1, on, off);
    S.committing = 0;
    u8 *r = request(h);
    if (!r) return 0;                                            /* failed and freed already */
    if (!AT(r, 0x7D, u8)) { request_free(h); return 0; }
    S.flight = h;
    S.flight_at = S.frame;
    if (S.early) dress(args);
    return 1;
}
static int in_flight(void) {                                     /* +0x7C: set by commit(), cleared when the ped has it or the load failed */
    u8 *r = S.flight ? request(S.flight) : 0;
    if (r && AT(r, 0x7C, u8) && S.frame - S.flight_at < LOAD_FRAMES) return 1;
    if (S.flight) S.landed = S.frame;
    S.flight = 0;
    return 0;
}

/* ---- what a ped wears: outfit +0x160 u32 count, +0x168 blocks of three {item *, struct piece *, ...} (0x28 each) */
static u8 **worn(u8 *outfit, u32 i) { return (u8 **)(AT(outfit, 0x168 + i / 3 * 8, u8 *) + i % 3 * 0x28); }
static u32 body_part(u32 category) {
    for (u32 i = 0; i < CATEGORY_COUNT; i++)
        if (AT(CATEGORIES, i * 0x28, u32) == category) return AT(CATEGORIES, i * 0x28 + 0x20, u8);
    return 0;
}
static int is_hair(u32 category) {                               /* joaat: hair, beard, brows, lashes */
    return category == 0x864B03AE || category == 0x44D2709F || category == 0x7C50AD43 || category == 0x83A664E7;
}
static u32 body_of(u8 *outfit) { return AT(outfit, 0x154, u32) ? AT(*AT(outfit, 0x158, u8 **), 0x184, u8) : 2; }
static int left_out(u8 *outfit, u8 *item) { return slot_has(body_of(outfit), AT(item, 0x50, u32), TAG_LEFT_OUT) & 0xFF; }
/* One item: 0 = clothes, i.e. undress() takes it off: whatever is not part of the body, for Lucia whatever is not flagged 1
   (No clothing 2.2). Hair and the slots a capture leaves out stay: 0x100. */
static u32 stays(u8 *outfit, int n, u8 *item) {
    u32 category = AT(item, 0x54, u32), body = body_part(category);
    if (n == 1 && body != 1) body = 0;
    return !body && (is_hair(category) || left_out(outfit, item)) ? 0x100 : body;
}
static u32 look(u8 *outfit, int n) {                             /* fills S.items, returns the number of clothes */
    u32 clothes = 0, count = AT(outfit, 0x160, u32);
    for (u32 i = 0; i < count; i++) {
        u8 **w = worn(outfit, i);
        u32 body = stays(outfit, n, w[0]);
        clothes += !body;
        if (i < WORN_MAX) { S.items[i].category = AT(w[0], 0x54, u32); S.items[i].item = AT(w[1], 0, u32); S.items[i].body = body; }
    }
    S.worn = count;
    return S.clothes = clothes;
}
static void remember(u8 *outfit, int n, u32 clothes) {           /* the clothes the ped has on -> the list, if they changed */
    struct who *w = &S.who[n];
    if (clothes > PIECES) return;
    int same = w->count == clothes;
    for (int write = 0; write < 2; write++) {
        u32 k = 0;
        if (write) { if (same) return; w->version++; }
        for (u32 i = 0; i < AT(outfit, 0x160, u32) && k < clothes; i++) {
            u8 **e = worn(outfit, i);
            if (stays(outfit, n, e[0])) continue;
            struct piece p = { AT(e[1], 0, u32), AT(e[1], 4, u32), AT(e[1], 0x10, u32) }, *at = &w->list[k++];
            if (write) *at = p;
            else same = same && at->hash == p.hash && at->variation == p.variation && at->group == p.group;
        }
        if (write) { w->count = k; w->version++; }
    }
}

static int who_is(u8 *ped) {                                     /* model hash: 0 Jason, 1 Lucia, -1 anyone else */
    u8 *model = ped ? AT(ped, 0x20, u8 *) : 0;
    u64 hash = model ? AT(model, 0x60, u64) : 0;
    return hash == 0xFBF1DAE41545B75Dull ? 0 : hash == 0x6B13B6B43F959856ull ? 1 : -1;
}
/* Dressed = at least half of the listed clothes are on, not counting what undressing leaves on. Only then the list follows
   what the ped wears: a holster the game adds to an undressed player, or an undressed save, never replaces it. */
static void judge(u8 *ped, u8 *outfit, int n, u32 clothes) {
    struct who *w = &S.who[n];
    u32 ref = ref_of(ped);
    if (w->ped != ref) { w->ped = ref; w->kept_off = 0; w->frame = S.frame - SETTLE_FRAMES; }   /* a load, a character switch */
    if (in_flight()) return;
    int settling = w->kept_off && S.frame - w->frame < SETTLE_FRAMES;
    if (w->kept_off && clothes < w->least) w->least = clothes;
    u32 base = w->least < w->count ? w->least : 0;               /* not below: nothing came off, undressing failed */
    w->dressed = !settling && clothes > base && clothes >= base + (w->count - base + 1) / 2;
    if (w->dressed) { w->kept_off = 0; remember(outfit, n, clothes); }
    w->bare = !w->dressed && w->count;
}

static int undress(u8 *ped, u8 *outfit, int n, u32 clothes) {
    struct who *w = &S.who[n];
    u32 bare = captured(ped, BODY);
    if (!bare) return 0;
    if (n == 1)
        for (u32 i = AT(request(bare), 0x4C, u32); i--;) {
            struct item it = AT(request(bare), 0x50, struct item *)[i];
            item_remove(it.hash, bare);
            item_add(&it, bare, 0, 1);
        }
    for (u32 i = 0; i < AT(outfit, 0x160, u32); i++) {           /* the haircut stays, also one the game calls clothing */
        u8 **e = worn(outfit, i);
        if (is_hair(AT(e[0], 0x54, u32)) && !left_out(outfit, e[0])) item_add((struct item *)e[1], bare, 0, 0);
    }
    if (!put_on(ped, bare)) return 0;
    w->dressed = w->script = 0;
    w->least = clothes;
    w->kept_off = w->bare = 1;
    w->frame = S.frame;
    S.undressed++;
    return 1;
}
static int dress_again(u8 *ped, u8 *outfit, int n) {             /* the ped as it is, plus the clothes in the list */
    struct who *w = &S.who[n];
    u32 h = captured(ped, EVERYTHING), groups_done[65];
    if (!h) return 0;
    for (u32 i = 0; i < 65; i++) ((volatile u32 *)groups_done)[i] = 0;
    for (u32 i = 0; i < w->count; i++) {
        struct piece *p = &w->list[i];
        capture_item(&h, body_of(outfit), p->group, p->hash, p->variation, groups_done, 0, 0);
    }
    if (!put_on(ped, h)) return 0;
    w->kept_off = 0;                                             /* bare and the list stay until the clothes are seen on */
    S.dressed++;
    return 1;
}

/* ---- instead of the lock call in native PLAYER_PED_ID, which scripts call all the time */
void tick(void *script_lock) {
    lock(script_lock);
    S.ticked = S.frame;
    if (!S.loaded) return;
    u32 pressed = S.pressed;
    int press = pressed != S.handled;
    if (!press && ++S.calls % SAMPLE_CALLS) return;
    S.handled = pressed;
    if (press && S.frame - S.pressed_at > PRESS_FRAMES) { S.refused++; return; }   /* no script ran for a while (loading) */
    lock(OUTFIT_LOCK);
    u8 *ped = PLAYER;
    int n = who_is(ped), done = 0;
    u8 *outfit = n < 0 ? 0 : outfit_of(AT(ped, 0x9C, u32));
    u32 can = NOT_NOW;
    if (outfit) {
        struct who *w = &S.who[n];
        u32 clothes = look(outfit, n);
        judge(ped, outfit, n, clothes);
        int off = w->dressed && w->stored == w->version && clothes <= PIECES;   /* nothing comes off before it is stored */
        if (!in_flight()) can = w->bare || off ? READY : !w->count && !clothes ? NOTHING_KEPT : NOT_NOW;
        if (press && can == READY) {
            done = w->bare ? dress_again(ped, outfit, n) : undress(ped, outfit, n, clothes);
            if (in_flight()) can = NOT_NOW;
        }
    }
    S.ready = can;
    S.refused += press && !done;
    unlock(OUTFIT_LOCK);
}

/* ---- a finished request is about to go on a ped (outfit lock held): 1 = leave the ped as it is
   Story scripts put Lucia's outfit back on within a second and try again later (VI-Patch issues #32, #56, #119). As long as
   she or Jason is undressed by us, the outfit scripts put on in the first seconds stays off; any other one goes on. */
static u32 signature(u8 *r) {
    u32 s = 1;
    struct item *it = AT(r, 0x50, struct item *);
    for (u32 i = 0; i < AT(r, 0x4C, u32); i++) s += it[i].hash * 31 + it[i].variation;
    return s;
}
int guard(u8 *ped, u8 *r) {
    if (AT(r, 0x60, u8) != KIND_SCRIPT || ped != PLAYER) return 0;
    int n = who_is(ped);
    if (n < 0) return 0;
    struct who *w = &S.who[n];
    if (!w->kept_off || w->ped != ref_of(ped)) return 0;
    u32 s = signature(r);
    int first = in_flight() || S.frame - S.landed < STORY_FRAMES;
    if (first) w->script = s;
    if (s != w->script) { S.let_through++; return 0; }
    S.blocked++;
    S.blocked_late += !first;
    return 1;
}
