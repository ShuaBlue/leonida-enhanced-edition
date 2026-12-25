#include <stdio.h>
#include <assert.h>
#include "radio_cover.h"

int main(void) {
    struct radio_cover_retry r = {0};
    assert(radio_cover_poll(&r, 9000) == COVER_WAIT);
    radio_cover_lost(&r, 10000);
    assert(radio_cover_poll(&r, 10250) == COVER_WAIT);
    assert(radio_cover_poll(&r, 10470) == COVER_WAIT);
    assert(!r.attempts);
    /* A new game must not inherit the previous game's pending request. */
    radio_cover_reset(&r);
    assert(radio_cover_poll(&r, 12000) == COVER_WAIT);
    for (int i = 0; i < 2; i++) {
        int64_t start = 13000 + 2000 * i;
        radio_cover_lost(&r, start);
        assert(radio_cover_poll(&r, start + 749) == COVER_WAIT);
        assert(radio_cover_poll(&r, start + 750) == COVER_REBUILD);
        assert(radio_cover_poll(&r, start + 1000) == COVER_WAIT);
        assert(r.attempts == i + 1);
    }
    radio_cover_lost(&r, 18000);
    assert(radio_cover_poll(&r, 18000) == COVER_STOP);
    assert(r.attempts == 2);
    /* A spent allowance belongs to just one game, even without restarting
       the controller. Each new loss must get its own full grace period. */
    radio_cover_reset(&r);
    assert(!r.attempts && !r.pending);
    assert(radio_cover_poll(&r, 19000) == COVER_WAIT);
    radio_cover_lost(&r, 20000);
    assert(radio_cover_poll(&r, 20749) == COVER_WAIT);
    assert(radio_cover_poll(&r, 20750) == COVER_REBUILD);
    assert(r.attempts == 1);

    /* Two short shutdowns must not prevent recovery in the next game. */
    for (int i = 0; i < 2; ++i) {
        int64_t start = 22000 + 2000 * i;
        radio_cover_reset(&r);
        assert(radio_cover_poll(&r, start) == COVER_WAIT);
        radio_cover_lost(&r, start);
        assert(radio_cover_poll(&r, start + 625) == COVER_WAIT);
        assert(!r.attempts);
    }
    radio_cover_reset(&r);
    assert(radio_cover_poll(&r, 26000) == COVER_WAIT);
    radio_cover_lost(&r, 27000);
    assert(radio_cover_poll(&r, 27750) == COVER_REBUILD);
    assert(r.attempts == 1);
    puts("radio cover retry tests passed");
}
