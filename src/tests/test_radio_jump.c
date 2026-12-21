/* Live broadcast jump (radio_jump): only lengths already known, never a file read. */
#include <assert.h>
#include <stdio.h>
#include "radio/player/playlist.h"

static int near(double a, double b) { return a - b < 1e-9 && b - a < 1e-9; }

int main(void) {
    /* tracks 0..4; the folder plays 3, 0, 4, 1 */
    double dur[5] = {100, 200, 0, 50, 300};
    int ord[4] = {3, 0, 4, 1};
    double t = 20;
    assert(radio_jump(dur, ord, 4, 0, &t) == 0 && near(t, 20));       /* inside the first song */
    t = 49.5;
    assert(radio_jump(dur, ord, 4, 0, &t) == 1 && near(t, 0));        /* the last second: next song from the top */
    t = 170;
    assert(radio_jump(dur, ord, 4, 0, &t) == 2 && near(t, 20));       /* 50 + 100, then 20 s into the third */
    t = 650 * 3 + 70;
    assert(radio_jump(dur, ord, 4, 0, &t) == 1 && near(t, 20));       /* whole laps of 650 s fall away */

    dur[1] = 0;                                                       /* the fourth song not measured yet */
    t = 500;
    assert(radio_jump(dur, ord, 4, 0, &t) == 3 && near(t, 0));        /* stops there, from its start */
    t = 650 * 50;
    assert(radio_jump(dur, ord, 4, 0, &t) == 3 && near(t, 0));        /* no lap without every length */

    dur[0] = -1;                                                      /* unreadable: plays as nothing */
    t = 80;
    assert(radio_jump(dur, ord, 4, 0, &t) == 2 && near(t, 30));

    double on_air[3] = {0, 200, 300};                                 /* the song on air not measured yet */
    int o3[3] = {0, 1, 2};
    t = 123;
    assert(radio_jump(on_air, o3, 3, 0, &t) == 0 && near(t, 123));    /* resumes in place, not from the top */
    t = 3;
    assert(radio_jump(on_air, o3, 3, 0, &t) == 0 && near(t, 3));
    t = 260;
    assert(radio_jump(on_air, o3, 3, 1, &t) == 2 && near(t, 60));     /* a known song on air still walks on */
    t = 600;
    assert(radio_jump(on_air, o3, 3, 1, &t) == 0 && near(t, 0));      /* to the unmeasured one: from its top */

    double none[2] = {-1, -1};
    int o2[2] = {0, 1};
    t = 40;
    assert(radio_jump(none, o2, 2, 1, &t) == 1 && near(t, 0));        /* nothing readable: start over, no endless walk */
    t = -3;
    assert(radio_jump(dur, ord, 4, 9, &t) == 0 && near(t, 0));        /* bad position and time */
    t = 5;
    assert(radio_jump(dur, ord, 0, 0, &t) == 0 && near(t, 0));
    puts("Custom radio broadcast jump tests passed");
    return 0;
}
