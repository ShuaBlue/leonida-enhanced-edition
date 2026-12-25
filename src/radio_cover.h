/* After removing a lost picture, wait through a short shutdown window
 * before asking the UI to allocate a replacement. No texture lives here. */
#ifndef LEONIDA_RADIO_COVER_H
#define LEONIDA_RADIO_COVER_H
#include <stdint.h>

struct radio_cover_retry {
    int attempts, pending;
    int64_t since;
};
enum radio_cover_action { COVER_WAIT, COVER_REBUILD, COVER_STOP };

/* The controller can outlive the game that used up these attempts. */
static inline void radio_cover_reset(struct radio_cover_retry *r) {
    *r = (struct radio_cover_retry){0};
}
static inline void radio_cover_lost(struct radio_cover_retry *r, int64_t now) {
    r->pending = 1;
    r->since = now;
}
static inline enum radio_cover_action radio_cover_poll(struct radio_cover_retry *r, int64_t now) {
    if (!r->pending) return COVER_WAIT;
    if (r->attempts >= 2) { r->pending = 0; return COVER_STOP; }
    if (now - r->since < 750) return COVER_WAIT;
    r->pending = 0;
    r->attempts++;
    return COVER_REBUILD;
}
#endif
