#include <assert.h>
#include <stdio.h>
#include "cash_picker.h"

enum { HEAP = 0x1000, CTRL = 0x1040, STEP = 0x1100, CTRL_CLASS = 12, STEP_CLASS = 15 };
static uint8_t heap[0x150];
static int fail, reads;
static struct ca_pick pick;
static struct ca_vm vm = { HEAP, sizeof heap, { CTRL_CLASS, STEP_CLASS } };

static int read_snapshot(uint64_t at, void *dst, size_t n) {
    assert(at >= HEAP && at - HEAP <= sizeof heap - n);
    if (++reads == fail) return -1;
    memcpy(dst, heap + at - HEAP, n);
    return 0;
}

static void put32(size_t at, int32_t x) { memcpy(heap + at - HEAP, &x, 4); }

static int parse(void) {
    reads = 0;
    return ca_read_atm(read_snapshot, &vm, CTRL, &pick);
}

static void money(int32_t wallet, int32_t wallet_room, int32_t bank, int32_t bank_room) {
    put32(CTRL + 0x50, wallet);
    put32(CTRL + 0x54, wallet_room);
    put32(CTRL + 0x58, bank);
    put32(CTRL + 0x5C, bank_room);
}

/* the presses a step takes, when every one does what it should: never past the goal, and the goal in the end */
static void step(int64_t by, int32_t want, int presses) {
    int64_t goal = pick.amount + by;
    struct ca_pick p = pick;
    if (goal < p.min) goal = p.min;
    if (goal > p.max) goal = p.max;
    assert(goal == want);
    int dir = want > p.amount ? 1 : -1, n = 0;
    for (; p.amount != want; n++) {
        int32_t from = p.amount, size = CA_SIZES[ca_size(&p, want)];
        assert(n < 50 && !ca_made(&p, from, dir, size));
        p.amount = from + dir * size;                       /* the game's own bounds */
        if (p.amount > p.max) p.amount = p.max;
        if (p.amount < p.min) p.amount = p.min;
        assert(ca_made(&p, from, dir, size) == 1 && (want - p.amount) * dir >= 0);
        struct ca_pick q = p;
        q.amount = from + dir;
        assert(size == 1 || p.amount == q.amount || ca_made(&q, from, dir, size) == 2);
        q.amount = from - dir;
        assert(ca_made(&q, from, dir, size) == -1);
        q.amount = from + dir * (size + 1);
        assert(ca_made(&q, from, dir, size) == -1);
    }
    assert(n == presses);
}

/* a module with 700 classes at 0x20000, its table at 0x20100 */
enum { MODULE = 0x20000, TABLE = 0x20100, CLASSES = 700, VTABLE = 0x77 };
static uint8_t module[0x100 + CLASSES * CA_REC];

static int read_module(uint64_t at, void *dst, size_t n) {
    if (at < MODULE || at - MODULE > sizeof module - n) return -1;
    memcpy(dst, module + at - MODULE, n);
    return 0;
}

static void test_classes(void) {
    const struct ca_cls c = { 0x1122334455667788ull, 0x99AABBCCu, 400, 0x80, "test" };
    uint64_t q = VTABLE;
    uint32_t n = CLASSES;
    struct ca_mod m;
    memcpy(module, &q, 8); memcpy(module + 0x28, &n, 4); q = TABLE; memcpy(module + 0x30, &q, 8);
    for (uint32_t i = 0; i < CLASSES; i++) {
        uint8_t *r = module + 0x100 + i * CA_REC;
        uint16_t size = 0x80;
        q = MODULE;
        memcpy(r + 0x1C, &i, 4); memcpy(r + 0x50, &q, 8); memcpy(r + 0x70, &size, 2);
    }
    assert(ca_mod_of(read_module, VTABLE, TABLE + 5 * CA_REC, &m) && m.base == MODULE && m.count == CLASSES);
    assert(!ca_mod_of(read_module, VTABLE, TABLE + 5 * CA_REC + 8, &m));
    assert(!ca_mod_of(read_module, VTABLE + 1, TABLE + 5 * CA_REC, &m));
    assert(ca_mod_read(read_module, VTABLE, MODULE, &m) && !ca_cls_find(read_module, &m, &c));
    uint8_t *r = module + 0x100 + 395 * CA_REC;           /* five classes fewer before it than last time */
    memcpy(r + 0x10, &c.h1, 8); memcpy(r + 0x18, &c.h2, 4);
    assert(ca_cls_find(read_module, &m, &c) == TABLE + 395 * CA_REC);
    r[0x6C] = CA_FINALIZER;
    assert(ca_cls_find(read_module, &m, &c) == 1);
    r[0x6C] = 0; r[0x70] = 0x88;
    assert(ca_cls_find(read_module, &m, &c) == 1);
}

int main(void) {
    put32(CTRL, CTRL_CLASS);
    put32(CTRL + 0x48, STEP);
    put32(CTRL + 0x80, 0x101);
    put32(STEP, STEP_CLASS);
    put32(STEP + 0x20, 0x10101);
    put32(CTRL + 0x64, 4);                                 /* the withdrawal read on the console on 2026-12-21 */
    money(0, 20000, 44144, 1955856);
    put32(CTRL + 0x68, 100);
    put32(CTRL + 0x70, 44144);
    put32(STEP + 0x30, 100);
    assert(parse() && pick.amount == 100 && pick.max == 20000 && pick.min == 10);
    assert(pick.shown == STEP && !pick.dir && !pick.last);
    struct ca_pick first = pick;
    assert(ca_same_picker(&first, &pick));
    step(1, 101, 1); step(-1, 99, 1); step(100, 200, 1); step(-100, 10, 1); step(1000, 1100, 1); step(-1000, 10, 1);
    step(1000000, 20000, 2); step(INT32_MAX, 20000, 2); step(0, 100, 0); step(1134, 1234, 9); step(19899, 19999, 36);
    put32(CTRL + 0x68, 19999); put32(STEP + 0x30, 19999);
    assert(parse()); step(1000, 20000, 1); step(1, 20000, 1);
    put32(CTRL + 0x68, 20000); put32(STEP + 0x30, 20000);
    assert(parse()); step(1000, 20000, 0); step(-1000, 19000, 1);
    put32(CTRL + 0x68, 20001); put32(STEP + 0x30, 20001);
    assert(!parse());                                     /* above the game's own limit: not understood */

    put32(CTRL + 0x64, 2);                                 /* deposit: the wallet, or the room in the account */
    money(2000, 18000, 42144, 1957856);
    put32(CTRL + 0x68, 2000);
    assert(!parse());
    put32(STEP + 0x38, 2000);
    assert(parse() && pick.max == 2000 && !ca_same_picker(&first, &pick));
    money(2000, 18000, 1999500, 500);
    assert(!parse());
    money(7, 19993, 0, 2000000);
    put32(CTRL + 0x68, 7); put32(STEP + 0x38, 7);
    assert(parse() && pick.min == 7 && pick.max == 7); step(1000, 7, 0); step(-1000, 7, 0);
    put32(CTRL + 0x64, 1);
    assert(!parse());

    put32(CTRL + 0x64, 4);
    money(0, 20000, 44144, 1955856);
    put32(CTRL + 0x68, 100); put32(STEP + 0x30, 99);
    assert(!parse());                                      /* what is shown and what is counted differ */
    put32(STEP + 0x30, 100);
    put32(STEP + 0x20, 1);
    assert(!parse());
    put32(STEP + 0x20, 0x10101); put32(CTRL + 0x80, 1);
    assert(!parse());
    put32(CTRL + 0x80, 0x101);
    for (fail = 1; fail <= 2; fail++) assert(!parse());
    fail = 0;
    put32(STEP, 16);
    assert(!parse());
    put32(STEP, STEP_CLASS);
    put32(CTRL + 0x48, STEP + 0x18);
    assert(!parse() && reads == 1);
    put32(CTRL + 0x48, CTRL + 8);
    assert(!parse() && reads == 1);
    struct ca_vm end = { UINT64_MAX - 7, 16, { 0 } };
    assert(!ca_fits(&end, UINT64_MAX - 7, 8) && !ca_fits(&vm, HEAP + 1, 4));
    test_classes();

    struct ca_buttons buttons = {0};
    assert(ca_input(&buttons, CA_RIGHT, 0, 0, 0, 0) == 1);
    assert(!ca_input(&buttons, CA_RIGHT, 0, 0, 319, 0));
    assert(ca_input(&buttons, CA_RIGHT, 0, 0, 320, 0) == 1);
    assert(!ca_input(&buttons, CA_RIGHT, 0, 0, 394, 0));
    assert(!ca_input(&buttons, CA_RIGHT, 0, 0, 395, 1));
    assert(ca_input(&buttons, CA_RIGHT, 0, 0, 396, 0) == 1);
    assert(ca_input(&buttons, CA_LEFT, 0, 0, 405, 0) == -1);
    assert(ca_input(&buttons, CA_L1, 0, 0, 500, 0) == -2);
    assert(ca_input(&buttons, CA_R1, 0, 0, 600, 0) == 2);
    assert(!ca_input(&buttons, CA_LEFT | CA_RIGHT, 0, 0, 700, 0));
    assert(!ca_input(&buttons, CA_LEFT | CA_L1, 0, 0, 750, 0));
    assert(!ca_input(&buttons, 0, 99, 0, 800, 0));
    assert(ca_input(&buttons, 0, 100, 0, 810, 0) == -3);
    assert(ca_input(&buttons, 0, 60, 0, 1130, 0) == -3);
    assert(!ca_input(&buttons, 0, 59, 0, 1250, 0));
    assert(ca_input(&buttons, 0, 0, 255, 1300, 0) == 3);
    assert(!ca_input(&buttons, 0, 255, 255, 1350, 0));
    assert(!ca_input(&buttons, CA_R1, 0, 255, 1400, 0));
    assert(!ca_others(CA_MASK, 128) && !ca_others(0, 128 + CA_STICK) && !ca_others(0, 128 - CA_STICK));
    assert(ca_others(0x4000, 128) && ca_others(CA_R2 | 0x40, 128) && ca_others(0, 255) && ca_others(0, 0));
    puts("ATM picker, step bounds and control tests passed");
    return 0;
}
