#include <assert.h>
#include <stdio.h>
#include "cash_picker.h"

enum { HEAP = 0x1000, CTRL = 0x1040, STEP = 0x1100, CTRL_CLASS = 12, STEP_CLASS = 15 };
static uint8_t heap[0x150];
static int fail, reads;
static struct ca_pick pick;

static int read_snapshot(uint64_t at, void *dst, size_t n) {
    assert(at >= HEAP && at - HEAP <= sizeof heap - n);
    if (++reads == fail) return -1;
    memcpy(dst, heap + at - HEAP, n);
    return 0;
}

static void put32(size_t at, int32_t x) { memcpy(heap + at - HEAP, &x, 4); }

static int parse(int skew) {
    reads = 0;
    return ca_read_picker(read_snapshot, HEAP, sizeof heap, CTRL_CLASS, STEP_CLASS, CTRL, skew, &pick);
}

int main(void) {
    put32(CTRL, CTRL_CLASS);
    put32(CTRL + 0x48, STEP);
    put32(CTRL + 0x80, 0x101);
    put32(STEP, STEP_CLASS);
    put32(STEP + 0x20, 0x10101);
    put32(CTRL + 0x64, 1);
    put32(CTRL + 0x68, 100);
    put32(CTRL + 0x70, 250);
    put32(STEP + 0x30, 100);
    assert(parse(0) && pick.amount == 100 && pick.max == 250 && pick.min == 10);
    assert(pick.amt2 == STEP + 0x30 && pick.can_inc && pick.can_dec);
    struct ca_pick first = pick;
    assert(ca_same_picker(&first, &pick) && pick.in_sync);
    assert(ca_target(&pick, 1) == 101 && ca_target(&pick, -1) == 99);
    assert(ca_target(&pick, 100) == 200 && ca_target(&pick, -100) == 10);
    assert(ca_target(&pick, 1000) == 250 && ca_target(&pick, -1000) == 10);
    put32(STEP + 0x20, 0x101);
    assert(parse(0) && ca_target(&pick, 1000) == 100);
    put32(STEP + 0x20, 0x10001);
    assert(parse(0) && ca_target(&pick, -1) == 100);
    put32(STEP + 0x20, 0x10101);
    put32(CTRL + 0x64, 2);
    assert(!parse(0));
    put32(STEP + 0x38, 100);
    assert(parse(0) && pick.amt2 == STEP + 0x38);
    assert(!ca_same_picker(&first, &pick));
    put32(CTRL + 0x64, 4);
    assert(!parse(0));
    put32(STEP + 0x30, INT32_MIN);
    put32(STEP + 0x38, 99);
    assert(!parse(0) && parse(1) && pick.amt2 == STEP + 0x38);
    assert(!pick.in_sync && ca_target(&pick, 100) == pick.amount);
    put32(STEP + 0x38, 98);
    assert(!parse(1));
    put32(STEP + 0x30, 100);
    put32(CTRL + 0x70, INT32_MAX);
    assert(parse(0) && pick.max == 100 && pick.amt2 == STEP + 0x30);
    for (fail = 1; fail <= 2; fail++) assert(!parse(0));
    fail = 0;
    put32(STEP, 16);
    assert(!parse(0));
    put32(STEP, STEP_CLASS);
    put32(CTRL + 0x48, STEP + 8);
    assert(!parse(0) && reads == 1);
    put32(CTRL + 0x48, CTRL + 8);
    assert(!parse(0) && reads == 1);
    assert(!ca_fits(UINT64_MAX - 7, 16, UINT64_MAX - 7, 8));
    assert(!ca_fits(HEAP, sizeof heap, HEAP + 1, 4));

    struct ca_buttons buttons = {0};
    assert(ca_input(&buttons, CA_RIGHT, 0, 0, 0, 0) == 1);
    assert(!ca_input(&buttons, CA_RIGHT, 0, 0, 319, 0));
    assert(ca_input(&buttons, CA_RIGHT, 0, 0, 320, 0) == 1);
    assert(!ca_input(&buttons, CA_RIGHT, 0, 0, 394, 0));
    assert(!ca_input(&buttons, CA_RIGHT, 0, 0, 395, 1));
    assert(ca_input(&buttons, CA_RIGHT, 0, 0, 396, 0) == 1);
    assert(ca_input(&buttons, CA_LEFT, 0, 0, 405, 0) == -1);
    assert(ca_input(&buttons, CA_L1, 0, 0, 500, 0) == -100);
    assert(ca_input(&buttons, CA_R1, 0, 0, 600, 0) == 100);
    assert(!ca_input(&buttons, CA_LEFT | CA_RIGHT, 0, 0, 700, 0));
    assert(!ca_input(&buttons, CA_LEFT | CA_L1, 0, 0, 750, 0));
    assert(!ca_input(&buttons, 0, 99, 0, 800, 0));
    assert(ca_input(&buttons, 0, 100, 0, 810, 0) == -1000);
    assert(ca_input(&buttons, 0, 60, 0, 1130, 0) == -1000);
    assert(!ca_input(&buttons, 0, 59, 0, 1250, 0));
    assert(ca_input(&buttons, 0, 0, 255, 1300, 0) == 1000);
    assert(!ca_input(&buttons, 0, 255, 255, 1350, 0));
    assert(!ca_input(&buttons, CA_R1, 0, 255, 1400, 0));
    puts("ATM picker, step bounds and control tests passed");
    return 0;
}
