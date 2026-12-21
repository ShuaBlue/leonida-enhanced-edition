/* Host test for radio_stall.h (Custom radio stall log, issue #12).
 *   cc -std=c11 -Wall -Wextra -Werror -O2 -Isrc src/tests/test_radio_stall.c -o /tmp/test_radio_stall
 * Polls every 250 ms as ri_watch_stall does. Counters: hits rise while the game calls Custom's player, frames rise
 * while the player has music, under rises when a call finds the ring dry. */
#include "radio_stall.h"
#include <stdio.h>

static int failures;
static struct rs_state s;
static struct rs_poll p;

/* n polls; play: 0 silent (game makes no call), 1 playing, 2 the player sends nothing. Returns the last event seen. */
static int run(int n, int play, int *kind) {
    int last = RS_NONE;
    for (int i = 0; i < n; i++) {
        p.now += 250;
        if (play) p.hits += 10;
        if (play == 1) p.frames += 10;
        if (play == 2) p.under += 10;
        int k = 0, ev = rs_step(&s, &p, &k);
        if (ev != RS_NONE) { last = ev; if (kind) *kind = k; }
    }
    return last;
}
static void expect(const char *what, int got, int want) {
    static const char *const name[] = { "nothing", "start", "back", "gone" };
    printf("%-64s -> %-7s (want %s)\n", what, name[got], name[want]);
    if (got != want) failures++;
}
static void expect_kind(const char *what, int got, int want) {
    printf("%-64s -> kind %d (want %d)\n", what, got, want);
    if (got != want) failures++;
}
static void fresh(void) {
    s = (struct rs_state){0};
    p = (struct rs_poll){ .veh = 0x1000, .heard = 1, .tuned = 1, .hits = 500, .under = 7, .frames = 900, .now = 100000 };
}

int main(void) {
    int kind = 0;

    fresh();
    p.heard = 0;                                   /* console 2026-12-21: radio off, +0x1008 and +0xF68 say on and Custom */
    expect("in a car with the radio off, silent 13 s", run(52, 0, NULL), RS_NONE);
    p.heard = 1;
    expect("radio turned on, Custom plays", run(8, 1, NULL), RS_NONE);
    expect("then silent 1.25 s", run(5, 0, &kind), RS_START);
    expect_kind("  the game renders no Custom audio", kind, 1);
    expect("plays again", run(1, 1, NULL), RS_BACK);

    fresh();
    expect("radio on with an emitter, Custom never starts (5 s)", run(20, 0, NULL), RS_NONE);

    fresh();
    expect("first poll after a reset: old counter values are no playing", run(1, 0, NULL), RS_NONE);
    expect("silent 2 s after that", run(8, 0, NULL), RS_NONE);

    fresh();
    run(4, 1, NULL);
    expect("plays, then the player sends no music for 1.25 s", run(5, 2, &kind), RS_START);
    expect_kind("  the player sends no music", kind, 2);
    p.tuned = 0;
    expect("tuned away during the stall", run(1, 0, NULL), RS_GONE);
    p.tuned = 1;
    expect("tuned back, silent 2 s before Custom starts", run(8, 0, NULL), RS_NONE);
    expect("then plays", run(2, 1, NULL), RS_NONE);
    expect("then silent 1.25 s", run(5, 0, NULL), RS_START);

    fresh();
    run(4, 1, NULL);
    expect("silent 0.75 s only", run(3, 0, NULL), RS_NONE);
    expect("plays again (no line for a short gap)", run(1, 1, NULL), RS_NONE);

    fresh();
    run(4, 1, NULL);
    p.heard = 0;                                   /* the pause menu */
    expect("paused 5 s", run(20, 0, NULL), RS_NONE);
    p.heard = 1;
    expect("unpaused, silent 1.5 s before Custom resumes", run(6, 0, NULL), RS_NONE);

    fresh();
    run(4, 1, NULL);
    p.veh = 0;
    expect("out of the car", run(4, 0, NULL), RS_NONE);
    p.veh = 0x2000;
    expect("into another car, silent 2 s", run(8, 0, NULL), RS_NONE);

    fresh();
    run(4, 1, NULL);
    p.veh = 0x2000;                                /* a vehicle change between two polls */
    expect("vehicle changed between two polls, silent 2 s", run(8, 0, NULL), RS_NONE);

    fresh();
    p.tuned = 1;                                   /* passenger: the wheel was left on Custom in this vehicle */
    run(4, 1, NULL);
    expect("passenger seat, plays then silent 1.25 s", run(5, 0, NULL), RS_START);

    fresh();
    int starts = 0;
    for (int i = 0; i < 25; i++) { run(2, 1, NULL); if (run(5, 0, NULL) == RS_START) starts++; }
    expect("25 stalls in a row: only the first 20 logged", starts == 20 ? RS_START : RS_NONE, RS_START);
    run(2, 1, NULL);
    p.now += 61000;
    expect("a minute later one more", run(5, 0, NULL), RS_START);

    if (failures) {
        printf("%d case(s) failed\n", failures);
        return 1;
    }
    printf("all stall log cases pass\n");
    return 0;
}
