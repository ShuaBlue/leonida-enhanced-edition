/* Exercise the radio mixer with two in-memory players and synthetic stereo samples. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "radioinject/ri.c"

struct RS RIST;
volatile struct RO RIOW;
const volatile u8 RIBM[128] = {[4] = 4};   /* live label uses station 34 */
u64 AUDG, OUTG;
static u8 decoded;
u8 GENF(void *wp) { (void)wp; return decoded; }

static struct { u8 pad[0x1548]; u32 tick; } mixer;
static struct { u8 pad[0x28]; u64 channels; } output;
static float channels[2][256];
static struct { float block[3][256]; s16 pcm[NFR][2]; } audio;
static u16 a[0x80], b[0x80];   /* wave players up to +0xF0 (headroom +0xEC) */

static void render(u16 *player, u32 tick, u16 station, u16 count) {
    player[0x34 / 2] = station;
    player[0x78 / 2] = count;
    player[8 / 2] = 0;
    player[10 / 2] = 1;
    mixer.tick = tick;
    channels[0][0] = channels[1][0] = 7;
    assert(ri_gen((u8 *)player) == decoded);
}

static void set_hr(u16 *player, float h) { memcpy((u8 *)player + 0xEC, &h, 4); }
static u32 bits(float h) { u32 b; memcpy(&b, &h, 4); return b; }
static int near(double x, double want, double rel) { double d = x - want, m = want < 0 ? -want : want; return (d < 0 ? -d : d) <= rel * m; }

/* 10^(h / 20) in double without libm: exp by its series */
static double ref_gain(double h) {
    double x = h * 2.302585092994046 / 20, t = 1, sum = 1;
    for (int n = 1; n < 40; n++) { t *= x / n; sum += t; }
    return sum;
}

static float gain_of(float h) { u32 b; memcpy(&b, &h, 4); return hr_gain(b); }

static void headroom_tests(void) {
    assert(gain_of(0) == 1.0f && gain_of(-0.0f) == 1.0f);
    for (int c = -800; c <= 800; c++) {                 /* every 0.01 dB of the range: 0.0046 dB at the ends */
        float h = c / 100.0f;
        assert(near(gain_of(h), ref_gain(h), c >= -500 && c <= 500 ? 1.4e-4 : 6e-4));
        if (c > -800) assert(gain_of(h) > gain_of((c - 1) / 100.0f));
    }
    assert(gain_of(8.01f) == 1.0f && gain_of(-8.01f) == 1.0f && gain_of(1e30f) == 1.0f && gain_of(-1e30f) == 1.0f);
    assert(hr_gain(0x7fc00000u) == 1.0f && hr_gain(0xffc00000u) == 1.0f && hr_gain(0x7f800000u) == 1.0f);   /* NaN, inf */
    /* console 2026-12-21, voice dumps of six station tracks: route gain * 10^(h / 20) = the station's constant */
    static const struct { float gain, h, k; } live[] = {
        {1.176078f, -1.29f, 1.01376f}, {1.213210f, -1.56f, 1.01376f}, {0.704615f, 3.13f, 1.01030f},
        {1.067667f, -0.45f, 1.01376f}, {0.608746f, 4.43f, 1.01376f}, {0.945044f, 0.58f, 1.01030f},
    };
    for (unsigned i = 0; i < sizeof live / sizeof live[0]; i++) assert(near(live[i].gain * gain_of(live[i].h), live[i].k, 1.4e-4));

    /* the copy: Custom's carrier is scaled by 10^(h / 20) and records h; the silent second player is not */
    memset(a, 0, sizeof a);
    memset(b, 0, sizeof b);
    memset((void *)&RIOW, 0, sizeof RIOW);
    RIST.rpos = 0;
    RIST.wpos = 4096;
    RIST.target = 52;
    RIST.hr = 0;
    audio.pcm[0][1] = audio.pcm[1][1] = -8192;
    set_hr(a, -6.0206f);                                /* the game's voice plays this player at 2.0: we write half */
    set_hr(b, 3.0f);
    render(a, 100, 52, 2);
    assert(near(channels[0][0], 0.0625, 5e-4) && near(channels[1][255], -0.125, 5e-4) && RIST.hr == bits(-6.0206f));
    render(b, 100, 34, 2);                              /* a label hop station in the same tick: the shared block at its own level */
    assert(near(channels[0][0], 0.125 * ref_gain(3.0), 5e-4) && near(channels[1][0], -0.25 * ref_gain(3.0), 5e-4));
    assert(RIST.hr == bits(-6.0206f));
    render(b, 100, 52, 2);                              /* the new song's player waits silent: nothing recorded */
    assert(channels[0][0] == 0 && channels[1][0] == 0 && RIST.hr == bits(-6.0206f));
    render(b, 101, 34, 1);                              /* live label hop station: our music at its own track level */
    assert(near(channels[0][0], -0.0625 * ref_gain(3.0), 5e-4) && RIST.hr == bits(-6.0206f));
    render(b, 103, 52, 2);                              /* the old player stopped: the new one carries, at its level */
    assert(near(channels[0][0], 0.125 * ref_gain(3.0), 5e-4) && near(channels[1][7], -0.25 * ref_gain(3.0), 5e-4));
    assert(RIST.hr == bits(3.0f));
    set_hr(b, 40.0f);                                   /* outside the range: not scaled */
    render(b, 104, 52, 2);
    assert(channels[0][0] == 0.125f && channels[1][7] == -0.25f && RIST.hr == bits(40.0f));
    RIST.flushreq++;                                    /* empty ring: silence whatever the headroom */
    set_hr(b, -3.0f);
    render(b, 105, 52, 2);
    assert(channels[0][0] == 0 && channels[1][255] == 0);
    RIST.wpos = RIST.rpos + 0xC000;                     /* a new song's player takes over after HOLD ticks */
    set_hr(a, 2.0f);
    u32 t = 106;
    for (; t < 106 + HOLD - 1; t++) {
        render(b, t, 52, 2);                            /* the old one renders first */
        render(a, t, 52, 2);
        assert(channels[0][0] == 0 && RIST.hr == bits(-3.0f));
    }
    render(a, t, 52, 2);                                /* the last tick of HOLD: first in the tick, still silent */
    assert(channels[0][0] == 0 && RIST.hr == bits(-3.0f));
    render(b, t++, 52, 2);
    render(a, t, 52, 2);                                /* HOLD ticks done, first in the tick: it takes over */
    assert(near(channels[0][0], 0.125 * ref_gain(2.0), 5e-4) && RIST.hr == bits(2.0f));
    render(b, t, 52, 2);                                /* the old one plays out silent */
    assert(channels[0][0] == 0 && RIST.hr == bits(2.0f));
    for (u32 end = t + HOLD + 1; ++t <= end; ) {        /* and stays silent, also when it renders first */
        render(b, t, 52, 2);
        assert(channels[0][0] == 0 && RIST.hr == bits(2.0f));
        render(a, t, 52, 2);
        assert(near(channels[0][0], 0.125 * ref_gain(2.0), 5e-4));
    }
    render(a, t++, 52, 2);                              /* the old one stops; it comes back as a new player */
    render(a, t++, 52, 2);
    for (u32 end = t + HOLD; t <= end; t++) {           /* after the one with the music in every tick: silent, */
        render(a, t, 52, 2);                            /* also once HOLD ticks are done */
        render(b, t, 52, 2);
        assert(channels[0][0] == 0 && RIST.hr == bits(2.0f));
    }
}

int main(void) {
    AUDG = (u64)&mixer;
    OUTG = (u64)&output;
    output.channels = (u64)channels;
    for (u32 i = 0; i < NFR; i++) {
        audio.pcm[i][0] = 4096;
        audio.pcm[i][1] = -8192;
    }
    RIST.ring = (u64)&audio;
    RIST.ver = MAGIC;
    RIST.gain = 1.0f / 32768.0f;
    RIST.wpos = 1024;
    RIST.target = 0xFFFF;
    decoded = 1;
    render(a, 1, 0xFFFF, 2);
    assert(channels[0][0] == 7 && RIST.rpos == 0);
    RIST.target = 52;
    render(a, 1, 41, 2);
    assert(channels[0][0] == 7 && RIST.rpos == 0);
    decoded = 0;
    render(a, 1, 52, 2);
    assert(channels[0][0] == 7 && RIST.rpos == 0);
    decoded = 1;
    render(a, 1, 52, 2);
    assert(channels[0][0] == 0.125f && channels[1][255] == -0.25f && RIST.rpos == 256);
    render(b, 1, 52, 2);  /* overlapping players do not double the beat */
    assert(channels[0][0] == 0 && channels[1][255] == 0 && RIST.rpos == 256);
    render(b, 1, 34, 1);
    assert(channels[0][0] == -0.0625f && RIST.rpos == 256);
    render(b, 4, 52, 2);  /* first player has stopped */
    assert(channels[0][0] == 0.125f && channels[1][0] == -0.25f && RIST.rpos == 512);
    RIST.flushreq++;
    render(b, 5, 52, 2);
    assert(RIST.rpos == 1024 && !channels[0][0] && !channels[1][0] && RIST.under == 1);
    RIST.rpos = NFR - 128;
    RIST.wpos = NFR + 128;
    audio.pcm[0][1] = 16384;
    render(b, 6, 52, 2);
    assert(channels[1][127] == -0.25f && channels[1][128] == 0.5f && RIST.rpos == NFR + 128);
    headroom_tests();
    puts("Custom radio mixer tests passed");
    return 0;
}
