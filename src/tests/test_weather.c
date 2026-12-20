/* Exercise the real pollers against synthetic season and cloud data. Also
   compile with -DWEATHER_OBSERVE=1 to check that every write stays off. */
#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Only the dictionary lookup is needed from the filter in this translation unit. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "colorfilter.h"
#pragma GCC diagnostic pop

#define W_ 0xD6B2440u
static uint64_t g_base = 0x400000;
static int g_on[2], writes;
static int64_t timestamp;
static unsigned char weather[0x800], world[0x10000], clock_data[32], story[16];
static uint64_t unavailable;
static void *region(uint64_t a, size_t n) {
    if (a == unavailable) return NULL;
    const struct { uint64_t addr; void *data; size_t len; } blocks[] = {
        {g_base + W_, weather, sizeof weather},
        {g_base + 0xDC08A20u, clock_data, sizeof clock_data},
        {g_base + 0xC2BD318u, story, sizeof story},
        {0x1000, world, sizeof world},
    };
    for (unsigned i = 0; i < sizeof blocks / sizeof *blocks; i++)
        if (n <= blocks[i].len && a - blocks[i].addr <= blocks[i].len - n)
            return (unsigned char *)blocks[i].data + (a - blocks[i].addr);
    return NULL;
}
static void put(uint64_t a, const void *p, size_t n) {
    void *dest = region(a, n);
    assert(dest);
    memcpy(dest, p, n);
}
static void u32(uint64_t a, uint32_t v) { put(a, &v, 4); }
static void u64(uint64_t a, uint64_t v) { put(a, &v, 8); }
static int cf_prd(void *ctx, uint64_t a, void *p, size_t n) {
    (void)ctx;
    void *src = region(a, n);
    if (!src) return -1;
    memcpy(p, src, n);
    return 0;
}
static int cf_pwr(void *ctx, uint64_t a, const void *p, size_t n) {
    (void)ctx;
    put(a, p, n);
    ++writes;
    return 0;
}
static int cfg_index(const char *k) { return !strcmp(k, "Rain fix"); }
static int64_t now_ms(void) { return timestamp; }
static int64_t wf_latest_save(void) { return 123; }
static void lg(const char *fmt, ...) { (void)fmt; }
static void notify(const char *fmt, ...) { (void)fmt; }
#include "weather_runtime.h"

static void decisions(void) {
    struct wf_state s;
    struct wf_sample w = {.clock = {0,28,1,2024,23,59,0,0}, .types = 168, .step = 1,
                          .want = {2,0}, .pin = -1, .target = -1};
    wf_init(&s);
    assert(wf_decide(&s, &w, 1) == WF_WAIT);
    w.clock = (struct wf_clock){0,29,1,2024,0,0,0,0};
    assert(wf_decide(&s, &w, 1) == WF_SEASON);
    wf_applied(&s, WF_SEASON);
    w.clock.minute++;
    assert(wf_decide(&s, &w, 1) == WF_WAIT);
    w.clock.year = 2023;
    assert(!wf_valid(&w));
    w.clock.year = 2024;
    w.pin = 168;
    assert(!wf_valid(&w));
    w.pin = 37;
    assert(wf_decide(&s, &w, 1) == WF_WAIT);
    assert(wf_decide(&s, &w, 2) == WF_WAIT);
    assert(s.saved_at >= 0); /* Save arrived with the clock paused. */
    w.clock.minute += 9;
    assert(wf_decide(&s, &w, 2) == WF_WAIT);
    w.clock.minute++;
    assert(wf_decide(&s, &w, 2) == WF_AFTER_SAVE);
    wf_applied(&s, WF_AFTER_SAVE);
    w.clock.minute++;
    assert(wf_decide(&s, &w, 2) == WF_WAIT);
    w.clock.minute++;
    assert(wf_decide(&s, &w, 3) == WF_WAIT);
    w.clock.minute += 11;
    assert(wf_decide(&s, &w, 3) == WF_WAIT); /* A re-pin wins over a new save. */
    w.clock.hour++;
    assert(wf_decide(&s, &w, 4) == WF_WAIT); /* Skip forgets elapsed lock time. */
    w.target = 10;
    w.hold = (int32_t)wf_seconds(&w.clock) - 2;
    w.clock.minute++;
    assert(wf_decide(&s, &w, 5) == WF_WAIT);
    w.target = -1;
    w.clock.minute++;
    assert(wf_decide(&s, &w, 5) == WF_WAIT);
    w.clock.minute++;
    assert(wf_decide(&s, &w, 5) == WF_EXPIRED);
    w.hold = 0;
    w.clock = (struct wf_clock){0,1,2,2024,0,0,0,0};
    for (int m = 0; m <= WF_STALE; m += 10) {
        w.clock.day = 1 + m / 1440;
        w.clock.hour = m / 60 % 24;
        w.clock.minute = m % 60;
        assert(wf_decide(&s, &w, 5) == (m < WF_STALE ? WF_WAIT : WF_AFTER_DAY));
    }
}

static void seasons(void) {
    struct wf_clock c = {0,22,8,2019,12,37,33,0};
    put(g_base + WF_CLOCK, &c, sizeof c);
    u32(g_base + W_, 168);
    u32(g_base + WF_TARGET, UINT32_MAX);
    u32(g_base + WF_PINNED, UINT32_MAX);
    u32(g_base + WF_FLAGS, 32);
    u64(g_base + WF_FLAGS + 8, 0x1000);
    uint64_t bucket = 0x1000 + (wf_story[1].flag & 31) * 12;
    u32(bucket, 1234);
    u32(bucket + 12, wf_story[1].flag);
    assert(wf_step() == 1);
    u32(g_base + WF_SETS - 8, 181);
    u32(g_base + WF_SETS + 8, 4);
    u64(g_base + WF_SETS, 0x2000);
    unsigned names[] = {4,2,1,0};
    for (int i = 0; i < 4; i++) {
        struct wf_set set = {.name = wf_story[names[i]].set, .n = 1, .cycles = 0x3000 + 64u*i};
        struct wf_cycle cy = {.name = wf_story[names[i]].cycle, .n = 52, .days = 0x4000};
        put(0x2000 + i * sizeof set, &set, sizeof set);
        put(set.cycles, &cy, sizeof cy);
    }
    struct wf_sample w;
    assert(!wf_sample_read(&w) && w.step == 1 && w.want.set == 2 && !w.want.cycle);
    unavailable = bucket;
    assert(wf_sample_read(&w));
    unavailable = 0;
    u32(g_base + WF_ACTIVE + 4, 1);
    assert(wf_sample_read(&w));
    u32(g_base + WF_ACTIVE + 4, 0);
    wf_reset();
    wf_tick();
    assert(!writes && !g_wf.have);
    g_on[0] = 1;
    wf_tick();
    assert(!writes && g_wf.have);
    ++c.minute;
    put(g_base + WF_CLOCK, &c, sizeof c);
    timestamp += 3000;
    wf_tick();
    assert(writes == !WEATHER_OBSERVE && !wf_sample_read(&w));
    assert(w.active.set == (WEATHER_OBSERVE ? 0 : 2));
}

static void rain(void) {
    writes = 0;
    assert(rf_cloud(0x6c98f28eu, 0.8f) == RF_RAIN_CLOUD);
    assert(rf_cloud(0x6c98f28eu, 0.799f) == RF_OVERCAST_CLOUD);
    assert(rf_cloud(0x6c98f28eu, NAN) == 0x6c98f28eu);
    assert(rf_cloud(0x6c98f28eu, 0.0f) == 0x6c98f28eu);
    assert(rf_cloud(0x6c98f28eu, 2.0f) == 0x6c98f28eu);
    assert(rf_cloud(1234, 1.0f) == 1234);
    u32(g_base + W_, 5);
    u32(g_base + W_ + 4, 3);
    u64(g_base + W_ + 0x38, 0x4000);
    u64(g_base + RF_RECS, 0x5000);
    u32(0x5000, RF_OVERCAST_CLOUD);
    u32(0x5170, RF_RAIN_CLOUD);
    u32(0x52e0, 0x6c98f28eu);
    struct rf_type t[5] = {
        {.name=11, .cloud=0x5000}, {.name=12, .modifier=100, .cloud=0x5170},
        {.name=13, .modifier=100, .cloud=0x52e0}, {.name=14, .modifier=101, .cloud=0x52e0},
        {.name=15, .cloud=0x52e0}
    };
    put(0x4000, t, sizeof t);
    u32(g_base + RF_REMAP, 2);
    u64(g_base + RF_REMAP + 4, 0x6000);
    const struct rf_name names[] = {{RF_OVERCAST_NAME,11}, {RF_RAIN_NAME,12}};
    put(0x6000, names, sizeof names);
    u64(g_base + CF_DICT_PTR, 0x7000);
    u32(g_base + CF_DICT_N, 2);
    u32(g_base + RF_MOD_N, 1);
    u32(g_base + RF_MOD_MAP, 101);
    u32(g_base + RF_MOD_MAP + 4, 102);
    for (unsigned i = 0; i < 2; i++) {
        u32(0x7000 + i*16, 100 + i*2);
        u64(0x7008 + i*16, 0x8000 + i*256);
        u32(0x8004 + i*256, 1);
        u64(0x8008 + i*256, 0x9000 + i*256);
        struct cf_prm p = {500, i ? 0.4f : 1.0f, 0.0f};
        put(0x9000 + i*256, &p, sizeof p);
    }
    rf_reset();
    g_on[1] = 1;
    rain_tick();
    timestamp += 5000;
    rain_tick();
    assert(writes == 0); /* Old rain ID must fail donor verification. */
    u32(0x9000, RF_RAIN_VAR);
    u32(0x9100, RF_RAIN_VAR);
    u32(0x5170, RF_OVERCAST_CLOUD);
    timestamp += 5000;
    rain_tick();
    assert(writes == 0);
    u32(0x5170, RF_RAIN_CLOUD);
    u32(0x8048, 0x80);
    timestamp += 5000;
    rain_tick();
    assert(writes == 0);
    u32(0x8048, 0);
    timestamp += 5000;
    rain_tick();
    assert(writes == (WEATHER_OBSERVE ? 0 : 2));
    assert(!cf_prd(NULL, 0x4000, t, sizeof t));
    assert(t[2].cloud == (WEATHER_OBSERVE ? 0x52e0 : 0x5170));
    assert(t[3].cloud == (WEATHER_OBSERVE ? 0x52e0 : 0x5000));
    assert(t[4].cloud == 0x52e0);
    timestamp += 70000;
    rain_tick();
    assert(writes == (WEATHER_OBSERVE ? 0 : 2));
    u64(0x4000 + 2 * sizeof *t + 0x28, 0x52e0);
    timestamp += 5000;
    rain_tick();
    assert(writes == (WEATHER_OBSERVE ? 0 : 3));
}
int main(void) {
    decisions();
    seasons();
    rain();
    printf("Weather and rain checks passed (observe = %d)\n", WEATHER_OBSERVE);
    return 0;
}
