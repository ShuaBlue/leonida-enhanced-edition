/* Custom radio stall log (issue #12), the decision part. Kept apart from vipatch.c so it can be checked on a PC
 * (tests/test_radio_stall.c). ri_watch_stall reads the game and the inject cave's counters every 250 ms and passes
 * them here; this file only decides when a stall starts and ends.
 *
 * A stall counts only where Custom should be heard and was heard: in a vehicle, game not paused, the vehicle's radio
 * on (radio +0x1008 == 1 and an emitter at +0xF90: entering a car whose radio is off leaves the emitter at 0 while
 * +0x1008 and +0xF68 still read on and Custom, console 2026-12-21), tuned to Custom (driver: +0xF68 is Custom's
 * station; passenger: the radio wheel was last left on Custom in this vehicle), and Custom has played (the cave's
 * player calls found music) since the player got in, turned the radio on, tuned to Custom or unpaused. Each of those
 * arms it again only once Custom plays. A logged stall ends when Custom plays again or a condition goes. */
#ifndef RADIO_STALL_H
#define RADIO_STALL_H
#include <stdint.h>

struct rs_poll {
    uint64_t veh;                 /* radio +0xF98: the player's vehicle, 0 on foot */
    int heard;                    /* radio on with an emitter, game not paused */
    int tuned;                    /* tuned to Custom (driver or passenger, see above) */
    uint32_t hits, under, frames; /* cave counters: player calls that found Custom, found the ring dry, blocks taken */
    int64_t now;                  /* ms */
};
struct rs_state {
    int have;                     /* counters seen once (the first poll only records them) */
    int armed;                    /* Custom played in this vehicle since the last change listed above */
    uint64_t veh;                 /* the vehicle it played in */
    int on, kind, said;           /* stall counted (1 s), its kind (1 game, 2 player), its start was logged */
    int64_t t, logged;            /* stall start, last logged start */
    uint32_t hits, under, frames, n;   /* last counters, stalls counted this game */
};
enum { RS_NONE, RS_START, RS_BACK, RS_GONE };   /* nothing; log a start; "playing again"; "radio off, tuned away or paused" */

/* One poll. Returns what to log; *kind is the stall's kind for RS_START. */
static int rs_step(struct rs_state *s, const struct rs_poll *p, int *kind) {
    int k = p->hits == s->hits ? 1 : p->frames == s->frames && p->under != s->under ? 2 : 0;   /* 1 game, 2 player, 0 playing */
    int first = !s->have, ev = RS_NONE;
    s->have = 1; s->hits = p->hits; s->under = p->under; s->frames = p->frames;
    if (!p->veh || !p->heard || !p->tuned || (s->armed && p->veh != s->veh)) {
        if (s->on && s->said) ev = RS_GONE;
        s->on = s->said = s->armed = s->kind = 0; s->t = 0;
        return ev;
    }
    if (first) return RS_NONE;
    if (!k) {                                     /* playing: a logged stall ends, and the log is armed */
        if (s->on && s->said) ev = RS_BACK;
        s->on = s->said = s->kind = 0; s->t = 0;
        s->armed = 1; s->veh = p->veh;
        return ev;
    }
    if (!s->armed) return RS_NONE;               /* not heard since the last change: silence is no stall */
    if (!s->t || (!s->on && k != s->kind)) { s->t = p->now; s->kind = k; }   /* a stall keeps its start */
    if (s->on || p->now - s->t < 1000) return RS_NONE;
    s->on = 1; s->n++;
    if (s->n <= 20 || p->now - s->logged > 60000) {   /* first 20 per game, then at most one a minute */
        s->logged = p->now; s->said = 1;
        *kind = s->kind;
        return RS_START;
    }
    return RS_NONE;
}
#endif
