/* LEONIDA > World: Weather, Time of Day and Season. The rows are our own u32 values in the game's memory (0 = the
   game's choice), so they start at 0 in every game and a payload restart finds them again. The game's weather thread
   carries out weather and clock requests (asm/weather_req.asm); its hook is in the game only while they are needed.
   A mission's weather wins: while a script pins, blends, holds or shifts the weather, nothing is written, and the
   player's pick comes back WR_BACK polls after the script let go. A lock a script left behind ends by the Weather fix
   rules (weather.h), which also run while the Weather row is set.
   Included by vipatch.c after weather_runtime.h; the decisions are tested in tests/test_world_rows.c. */
#ifndef LEONIDA_WORLD_ROWS_H
#define LEONIDA_WORLD_ROWS_H

#include "weather_runtime.h"

#define WR_BACK 3                 /* polls (seconds) without a script's weather before the pick comes back */
#define WR_BOX   0xE818600u       /* struct wr_box: asm/weather_req.asm S */
#define WR_CUR   0xD6B2750u       /* struct wr_block */
#define WR_OVER  0xD6B29D8u       /* i32 scripted override type, -1 none: it beats the pin (0x14CBD93) */
struct wr_box { uint32_t req; int32_t type, expect; uint32_t owned, time, sets, refused; };
struct wr_block {
    int32_t cur, next; uint8_t a[24];
    int32_t target; uint8_t b[20];
    int32_t hold, pin; uint8_t frozen, c[23];
    int32_t from, to;
};
_Static_assert(offsetof(struct wr_block, target) == 0x20 && offsetof(struct wr_block, hold) == 0x38 &&
               offsetof(struct wr_block, pin) == 0x3C && offsetof(struct wr_block, frozen) == 0x40 &&
               offsetof(struct wr_block, from) == 0x58, "weather state");

struct wr_view { struct wr_block w; int32_t over, owned, offset; float fraction; int64_t clock; };
struct wr_state {
    int want, clear, have;        /* the type last asked for; quiet polls; ofs / clock hold a sample */
    int32_t offset, forced; float fraction; int64_t clock;
};
enum wr_action { WR_WAIT, WR_BUSY, WR_SET, WR_RELEASE };
static void wr_init(struct wr_state *s) { memset(s, 0, sizeof *s); s->want = s->forced = -1; }

/* A script can also ask for a weather by moving the day offset to a day that has it (0x14F29F0 in 01.002.001): the
   pin goes and no lock is left. That weather is the script's until the schedule moves on. A load or a time skip
   changes the offset too, but with the clock. */
static int wr_forced(struct wr_state *s, const struct wr_view *v) {
    int64_t dt = v->clock - s->clock;
    int moved = s->have && (v->offset != s->offset || v->fraction != s->fraction);
    if (!s->have || dt < 0 || dt > WF_JUMP * 60 || (v->w.pin >= 0 && v->w.pin == v->owned)) s->forced = -1;
    else if (moved && v->w.pin < 0) s->forced = -2;    /* the type it brings shows from the next poll on */
    else if (s->forced == -2) s->forced = v->w.cur;
    else if (s->forced != v->w.cur) s->forced = -1;
    s->have = 1; s->offset = v->offset; s->fraction = v->fraction; s->clock = v->clock;
    return s->forced != -1;
}
/* type: the row's weather type, -1 = the game's weather. WR_BUSY = a script has the weather. */
static enum wr_action wr_decide(struct wr_state *s, const struct wr_view *v, int type) {
    const struct wr_block *w = &v->w;
    int forced = wr_forced(s, v);
    if (type < 0) { s->want = -1; s->clear = 0; return v->owned >= 0 ? WR_RELEASE : WR_WAIT; }
    if (forced || w->target >= 0 || w->hold || w->frozen || (w->from >= 0 && w->to >= 0) || v->over >= 0 ||
        (w->pin >= 0 && w->pin != v->owned)) { s->want = type; s->clear = 0; return WR_BUSY; }
    /* The pin alone is not enough: a blend or an override that ended can leave another type in the sky. */
    if (w->pin == type && w->cur == type && w->next == type) { s->want = type; s->clear = 0; return WR_WAIT; }
    if (s->want == type && ++s->clear < WR_BACK) return WR_WAIT;
    s->want = type; s->clear = 0;
    return WR_SET;
}

/* Season: 1..4 = the story's own cycle of that season. A script that selects a pair the story never uses (a mission's
   own cycle) keeps it until it goes back to a story pair. */
static const uint8_t SN_STEP[5] = { 0, 4, 2, 1, 0 };   /* row value -> wf_story: Winter 1, Spring 1, Summer 0, Autumn 0 */
struct sn_state { int want, clear, back; struct wf_pair home; };   /* home: the pair to go back to, valid if back */
static int sn_story(uint32_t set, uint32_t cycle) {
    for (int i = 0; i < WF_STEPS; i++) if (wf_story[i].set == set && wf_story[i].cycle == cycle) return 1;
    return 0;
}
/* w: a complete sample (weather_runtime.h), its pin -1 while the pin is the Weather row's; goal: the row's pair.
   1 = write *to. */
static int sn_decide(struct sn_state *s, const struct wf_sample *w, int row, struct wf_pair goal, struct wf_pair *to) {
    if (!row && !s->want && !s->back) return 0;
    if (w->pin >= 0 || w->target >= 0 || w->hold || !sn_story(w->set_name, w->cycle_name)) {
        if (row) s->want = row;
        s->clear = 0;
        return 0;
    }
    if (!row) {                                    /* back to the story's season, or to the one the row replaced */
        if (w->step < WF_STEPS) s->home = w->want;
        else if (!s->back) { s->want = 0; return 0; }
        *to = s->home;
        return !wf_same(w->active, *to) || (s->want = s->back = 0);
    }
    if (!s->back) { s->home = w->active; s->back = 1; }
    if (wf_same(w->active, goal)) { s->want = row; s->clear = 0; return 0; }
    if (s->want == row && ++s->clear < WR_BACK) return 0;
    s->want = row; s->clear = 0;
    *to = goal;
    return 1;
}

/* A new row value counts once it stands still for a poll, so scrolling to 13 does not run through twelve weathers. A
   value already there at the first look is from before a payload restart: it is in use. */
struct row_pick { uint32_t seen, used; int have; };
static int row_changed(struct row_pick *p, uint32_t v) {
    if (!p->have) p->used = v;
    int still = p->have && p->seen == v && p->used != v;
    p->seen = v; p->have = 1;
    if (still) p->used = v;
    return still;
}

/* ------------------------------------------------------------ in the game */
static const char *const WR_KEY[18] = { NULL, "am_sunny", "am_clear", "am_scattered_clouds", "am_clouds", "am_overcast",
    "am_haze", "am_misty", "am_fog", "am_drizzle", "am_shower", "am_rain", "am_heavyrain", "am_thunder_storm",
    "am_tropical_storm", "am_hurricane", "hail", "sandstorm" };
static const char *const WR_NAME[18] = { "the game's weather", "Sunny", "Clear", "Scattered clouds", "Clouds", "Overcast",
    "Haze", "Misty", "Fog", "Drizzle", "Showers", "Rain", "Heavy rain", "Thunderstorm", "Tropical storm", "Hurricane",
    "Hail", "Sandstorm" };
static const char *const SN_NAME[5] = { "the story's season", "Winter", "Spring", "Summer", "Autumn" };
static struct wr_state g_wr;
static struct sn_state g_sn;
static struct row_pick g_wr_row, g_td_row, g_sn_row;
/* a script has the weather, and the player was told since the last pick; the type of a request on its way; it was
   refused last time (logged once) */
static int g_wr_busy, g_wr_told, g_wr_asked, g_wr_refused;
static void world_reset(void) {
    wr_init(&g_wr);
    memset(&g_sn, 0, sizeof g_sn);
    memset(&g_wr_row, 0, sizeof g_wr_row); memset(&g_td_row, 0, sizeof g_td_row); memset(&g_sn_row, 0, sizeof g_sn_row);
    g_wr_busy = g_wr_told = g_wr_refused = 0; g_wr_asked = -1;
}
static int wr_box_read(struct wr_box *b) { return !g_own || cf_prd(NULL, g_base + WR_BOX, b, sizeof *b); }
/* The type the Weather row has pinned in this game, -1 = none. */
static int wr_owned(void) { struct wr_box b; return wr_box_read(&b) ? -1 : (int)b.owned - 1; }
static int wr_active(void) { return g_wr_row.used != 0; }
static int sn_active(void) { return g_sn.want || g_sn.back; }

/* The hook goes in with the first request and out when no row needs it. 0 = in the wanted state. */
static int wr_hook(int on) {
    int st = live_state(gWR, 2);
    if (st == on) return 0;
    return st < 0 || live_write(gWR, 2, on) ? -1 : 0;
}
static int wr_type(uint32_t row) {                /* the row value's weather type by name, -1 = not in this game */
    static uint8_t t[512 * 0x38];
    uint32_t n, h = joaat_l(WR_KEY[row]), name;
    uint64_t p;
    if (cf_prd(NULL, g_base + W_, &n, 4) || !n || n > 512 || cf_prd(NULL, g_base + W_ + 0x38, &p, 8) || !p ||
        cf_prd(NULL, p, t, n * 0x38ull)) return -1;
    for (uint32_t i = 0; i < n; i++) { memcpy(&name, t + i * 0x38, 4); if (name == h) return (int)i; }
    return -1;
}
/* Row value, clamped to its maximum; -1 = the row is not in the game (no tab). */
static int row_get(uint32_t title, const char *key, uint32_t val, uint32_t max) {
    uint32_t v;
    if (!row_here(title, joaat_l(key)) || cf_prd(NULL, g_base + val, &v, 4)) return -1;
    if (v > max) { v = max; cf_pwr(NULL, g_base + val, &v, 4); }
    return (int)v;
}
static void row_off(uint32_t val, const char *name) {
    uint32_t z = 0;
    cf_pwr(NULL, g_base + val, &z, 4);
    lg("%s row: another mod changed the weather code: not available in this game", name);
    notify("%s: not available, another mod changed the game's weather code", name);
}
/* A request: its fields first, the word the game waits for last. */
static int wr_ask(uint32_t req, int type, int expect) {
    int32_t f[2] = { type, expect };
    return cf_pwr(NULL, g_base + WR_BOX + 4, f, sizeof f) || cf_pwr(NULL, g_base + WR_BOX, &req, 4);
}
static int wr_view_read(struct wr_view *v, const struct wr_box *b) {
    struct wf_clock c;
    if (cf_prd(NULL, g_base + WR_CUR, &v->w, sizeof v->w) || cf_prd(NULL, g_base + WR_OVER, &v->over, 4) ||
        cf_prd(NULL, g_base + WF_DAYOFS, &v->offset, 4) || cf_prd(NULL, g_base + WF_DAYOFS + 4, &v->fraction, 4) ||
        cf_prd(NULL, g_base + WF_CLOCK, &c, sizeof c) || c.year < 1970 || c.year > 2038 || c.month < 0 || c.month > 11) return -1;
    v->owned = (int32_t)b->owned - 1;
    v->clock = wf_seconds(&c);
    return 0;
}
static void weather_row(const struct wr_box *b) {
    int row = row_get(OWNTOG_TITLE_46, "vip_weather", OWNTOG_VAL_46, 17);
    if (row < 0) return;
    if (row_changed(&g_wr_row, (uint32_t)row)) {
        lg("Weather row: %s", WR_NAME[row]);
        if (!row) notify("Weather: %s", WR_NAME[0]);
        g_wr_told = 0;
    }
    if (b->req) return;                            /* the last request waits for the game's next weather update */
    uint32_t used = g_wr_row.used;
    if (!used && !b->owned && g_wr_asked < 0) { wr_init(&g_wr); g_wr_busy = 0; return; }
    struct wr_view v;
    if (g_wr_asked >= 0) {
        int done = b->owned == (uint32_t)g_wr_asked + 1;
        if (done) notify("Weather: %s", WR_NAME[used]);
        else if (!g_wr_refused) lg("Weather row: the game changed its weather at that moment: asked again later");
        g_wr_refused = !done;
        g_wr_asked = -1;
    }
    if (wr_view_read(&v, b)) return;               /* not loaded yet */
    int type = used ? wr_type(used) : -1;
    if (used && type < 0) return;                  /* the weather table is being loaded */
    enum wr_action a = wr_decide(&g_wr, &v, type);
    if ((a == WR_BUSY) != g_wr_busy) {
        g_wr_busy = a == WR_BUSY;
        lg(g_wr_busy ? "Weather row: the game sets the weather itself (pin %d target %d hold %d override %d): %s waits"
                     : "Weather row: the game let go (pin %d target %d hold %d override %d): %s again",
           v.w.pin, v.w.target, v.w.hold, v.over, WR_NAME[used]);
    }
    if (g_wr_busy && !g_wr_told) {
        g_wr_told = 1;
        notify("Weather: the game sets its own now (a mission?). %s follows after it.", WR_NAME[used]);
    }
    if (a != WR_SET && a != WR_RELEASE) return;
    if (wr_hook(1)) {
        if (a == WR_SET) { row_off(OWNTOG_VAL_46, "Weather"); g_wr_row.used = 0; return; }
        int32_t none = -1;                         /* no way in for a request: the pin itself, then our mark */
        uint32_t z = 0;
        if (v.w.pin == v.owned) cf_pwr(NULL, g_base + WF_PINNED, &none, 4);
        cf_pwr(NULL, g_base + WR_BOX + offsetof(struct wr_box, owned), &z, 4);
        return;
    }
    if (wr_ask(a == WR_SET ? 1 : 2, type, v.w.pin)) { lg("Weather row: request not written"); return; }
    if (a == WR_SET) g_wr_asked = type;
    lg(a == WR_SET ? "Weather row: %s, type %d (was %d / %d, pin %d)" : "Weather row: released (%s, %d; was %d / %d, pin %d)",
       WR_NAME[used], type, v.w.cur, v.w.next, v.w.pin);
}
static void time_row(void) {
    int row = row_get(OWNTOG_TITLE_47, "vip_time_of_day", OWNTOG_VAL_47, 24);
    if (row < 0) return;
    if (!row_changed(&g_td_row, (uint32_t)row) || !row) return;
    uint32_t hour = (uint32_t)row % 24, ask = hour + 1;
    if (wr_hook(1)) { row_off(OWNTOG_VAL_47, "Time of Day"); g_td_row.used = 0; return; }
    if (cf_pwr(NULL, g_base + WR_BOX + offsetof(struct wr_box, time), &ask, 4)) { lg("Time of Day row: request not written"); return; }
    lg("Time of Day row: %02u:00", hour);
    notify("Time of day: %02u:00", hour);
}
static int sn_pair(int step, struct wf_pair *p) {  /* where that story season is in the game's tables; 0 = found */
    struct wf_set sets[WF_SEASONS];
    struct wf_cycle cycles[8];
    uint64_t table;
    if (cf_prd(NULL, g_base + WF_SETS, &table, 8) || !table || cf_prd(NULL, table, sets, sizeof sets)) return -1;
    for (unsigned i = 0; i < WF_SEASONS; i++) {
        if (sets[i].name != wf_story[step].set) continue;
        if (!sets[i].n || sets[i].n > 8 || cf_prd(NULL, sets[i].cycles, cycles, sets[i].n * sizeof *cycles)) return -1;
        for (unsigned k = 0; k < sets[i].n; k++)
            if (cycles[k].name == wf_story[step].cycle) { *p = (struct wf_pair){ i, k }; return 0; }
    }
    return -1;
}
static void season_row(void) {
    int row = row_get(OWNTOG_TITLE_48, "vip_season", OWNTOG_VAL_48, 4);
    if (row < 0) return;
    if (row_changed(&g_sn_row, (uint32_t)row)) {
        lg("Season row: %s", SN_NAME[row]);
        notify("Season: %s", SN_NAME[row]);
    }
    row = (int)g_sn_row.used;
    if (!row && !sn_active()) return;
    struct wf_sample w;
    struct wf_pair goal = {0, 0}, to, back;
    uint64_t zero = 0;
    if (wf_sample_read(&w) || (row && sn_pair(SN_STEP[row], &goal)) || !sn_decide(&g_sn, &w, row, goal, &to)) return;
    /* As the game's own switch (0x529BC10): the pair, and no day offset. */
    if (cf_pwr(NULL, g_base + WF_DAYOFS, &zero, 8) || cf_pwr(NULL, g_base + WF_ACTIVE, &to, sizeof to) ||
        cf_prd(NULL, g_base + WF_ACTIVE, &back, sizeof back) || !wf_same(to, back)) { lg("Season row: write failed"); return; }
    lg("Season row: season %u/%u -> %u/%u (%s)", w.active.set, w.active.cycle, to.set, to.cycle, SN_NAME[row]);
}
static void world_tick(void) {                     /* once a second, with the other rows */
    struct wr_box b;
    if (wr_box_read(&b)) return;
    weather_row(&b);
    time_row();
    season_row();
    if (!wr_active() && !wr_box_read(&b) && !b.req && !b.owned && !b.time && wr_hook(0))
        lg("World rows: the weather hook could not be taken out");
}
#endif
