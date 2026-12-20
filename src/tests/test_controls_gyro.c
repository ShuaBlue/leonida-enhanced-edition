#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include "gyro/gyro.c"

/* Run the shipped input logic on synthetic pad and camera data. These
   fixtures test control behaviour, not the game build's field offsets. */
u64 GPDIR;
const u8 VT_TP[] = {1}, VT_FP[] = {2};

struct pad {
    u32 buttons;
    u8 pad[0x1c - 4];
    float accel[3], turn[3];
    u8 reserved[0x50 - 0x34];
    u64 timestamp;
};
struct director {
    u8 pad[0x230];
    u64 camera;
    u8 reserved[0x300 - 0x238], weapon;
};
struct view {
    u64 type;
    u8 pad[0x30 - 8];
    float direction[3];
    u8 reserved[0x2c80 - 0x3c];
    float first[10];
    u8 gap[0x2e50 - 0x2ca8];
    float third[10];
};
_Static_assert(offsetof(struct pad, timestamp) == 0x50 && offsetof(struct view, third[8]) == 0x2e70,
               "synthetic camera and pad layout");

static void frame(struct pad *pad, struct S *s, u64 radio, int freecam) {
    pad->timestamp += 20000;
    gyro((u8 *)pad, s, radio, freecam);
}

int main(void) {
    _Alignas(16) struct view view = {.type = (u64)VT_TP, .direction = {0, 1, 0},
                                    .first = {-1, 1}, .third = {-1, 1}};
    struct director dir = {.camera = (u64)&view, .weapon = 1};
    u64 radio[0xf98 / 8 + 1] = {0};
    GPDIR = (u64)&dir;
    struct S s = {.mode = 1, .sens_yaw = 1, .sens_pitch = 2, .dz = 0.01f};
    struct pad p = {.accel = {0, 1, 0}, .turn = {0.51f, 1.01f, 0}};

    frame(&p, &s, 0, 0);                 /* no L2 */
    p.buttons = 0x100;
    frame(&p, &s, 0, 1);                 /* free camera */
    radio[0xf98 / 8] = 1;
    frame(&p, &s, (u64)radio, 0);        /* brake, not aim */
    assert(s.frames == 3 && !s.applied && !s.wrote);
    radio[0xf98 / 8] = 0;
    dir.weapon = 0xff;
    frame(&p, &s, (u64)radio, 0);        /* lowered weapon */
    assert(!s.wrote);
    dir.weapon = 1;
    frame(&p, &s, (u64)radio, 0);
    assert(s.wrote == 1 && fabsf_(view.third[8] - 0.02f) < 1e-6f);
    assert(fabsf_(view.third[9] - 0.02f) < 1e-6f && !view.first[8]);
    s.tpoff = 1;
    frame(&p, &s, 0, 0);
    assert(s.wrote == 1);
    view.type = (u64)VT_FP;
    s.fpoff = 1;
    frame(&p, &s, 0, 0);
    assert(s.wrote == 1);
    s.fpoff = 0;
    s.mode = 2;
    s.sens_yaw = -1;
    s.sens_pitch = -2;
    p.buttons = 0;
    dir.weapon = 0;
    view.first[0] = -0.01f;
    frame(&p, &s, 0, 0);
    assert(s.wrote == 2 && fabsf_(view.first[8] + 0.02f) < 1e-6f);
    assert(view.first[9] == -0.01f);      /* clamped to camera limit */
    view.first[8] = 1;
    frame(&p, &s, 0, 0);                 /* heading disagrees with direction */
    view.type = 0;
    frame(&p, &s, 0, 0);                 /* unsupported camera */
    assert(s.wrote == 2 && view.first[8] == 1);
    view.type = (u64)VT_FP;
    view.first[8] = 0;
    p.turn[0] = p.turn[1] = 0.005f;
    frame(&p, &s, 0, 0);
    assert(s.wrote == 2 && !view.first[8]);
    puts("Gyro camera and control tests passed");
    return 0;
}
