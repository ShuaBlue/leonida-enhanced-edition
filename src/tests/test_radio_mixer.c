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
static u16 a[64], b[64];

static void render(u16 *player, u32 tick, u16 station, u16 count) {
    player[0x34 / 2] = station;
    player[0x78 / 2] = count;
    player[8 / 2] = 0;
    player[10 / 2] = 1;
    mixer.tick = tick;
    channels[0][0] = channels[1][0] = 7;
    assert(ri_gen((u8 *)player) == decoded);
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
    puts("Custom radio mixer tests passed");
    return 0;
}
