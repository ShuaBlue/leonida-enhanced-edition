#ifndef LEONIDA_CASH_PICKER_H
#define LEONIDA_CASH_PICKER_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* VM layout from 01.002.001, still awaiting live confirmation. Read both
   objects in full and reject an inconsistent snapshot before handling input. */
#define CA_MAX_AMT 100000000

struct ca_pick {                          /* an open ATM picker */
    uint64_t ctrl, step;                  /* controller and step widget */
    int mode;                             /* 1 or 4 withdraw, 2 deposit */
    int can_dec, can_inc;                 /* the game's arrows */
    int in_sync;                          /* both amounts agree after the game's last step */
    int32_t amount, min, max;
    uint64_t amt1, amt2;                  /* the two amount fields */
};
static uint32_t ca_u32(const uint8_t *b, size_t o) { uint32_t v; memcpy(&v, b + o, 4); return v; }
static int32_t ca_i32(const uint8_t *b, size_t o) { int32_t v; memcpy(&v, b + o, 4); return v; }
static uint64_t ca_u64(const uint8_t *b, size_t o) { uint64_t v; memcpy(&v, b + o, 8); return v; }

static int ca_fits(uint64_t heap, uint64_t size, uint64_t obj, size_t n) {
    return heap && !(obj & 7) && size <= UINT64_MAX - heap &&
           obj >= heap && size >= n && obj - heap <= size - n;
}

static int ca_read_picker(int (*rd)(uint64_t, void *, size_t), uint64_t heap, uint64_t size,
                          uint64_t controller_class, uint64_t step_class, uint64_t ctrl,
                          int skew, struct ca_pick *o) {
    uint8_t c[0x90], s[0x50];
    if (!controller_class || !step_class || !ca_fits(heap, size, ctrl, sizeof c) ||
        rd(ctrl, c, sizeof c) || ca_u64(c, 0) != controller_class) return 0;
    uint64_t step = ca_u64(c, 0x48);
    if (!ca_fits(heap, size, step, sizeof s) || (step < ctrl + sizeof c && ctrl < step + sizeof s) ||
        rd(step, s, sizeof s) || ca_u64(s, 0) != step_class) return 0;
    if ((ca_u32(c, 0x80) & 0x0101u) != 0x0101u) return 0;
    uint32_t f = ca_u32(s, 0x20);
    if (!(f & 1u) || !(f & 0x00010100u)) return 0;
    uint32_t mode = ca_u32(c, 0x64);   /* hq: 1 withdraw, 2 deposit; withdraw read 4 on this console (2026-12-18) */
    if (mode != 1 && mode != 2 && mode != 4) return 0;
    int32_t a1 = ca_i32(c, 0x68), s30 = ca_i32(s, 0x30), s38 = ca_i32(s, 0x38);
    if (a1 < 0 || a1 > CA_MAX_AMT) return 0;
    /* A single game step can be in flight. For mode 4 require a unique
       matching amount field, even if the other field is also plausible. */
    int64_t d30 = (int64_t)s30 - a1, d38 = (int64_t)s38 - a1;
    int limit = skew ? 1 : 0;
    int match30 = s30 >= 0 && s30 <= CA_MAX_AMT && d30 >= -limit && d30 <= limit;
    int match38 = s38 >= 0 && s38 <= CA_MAX_AMT && d38 >= -limit && d38 <= limit;
    if ((mode == 1 && !match30) || (mode == 2 && !match38) || (mode == 4 && match30 == match38)) return 0;
    size_t so = mode == 2 || (mode == 4 && match38) ? 0x38 : 0x30;
    int32_t mx = ca_i32(c, 0x70);
    if (mx < a1 || mx > CA_MAX_AMT) mx = a1;        /* no trusted max: never above the amount shown */
    memset(o, 0, sizeof *o);
    o->ctrl = ctrl; o->step = step; o->mode = (int)mode;
    o->can_dec = (f & 0x100u) != 0; o->can_inc = (f & 0x10000u) != 0;
    o->in_sync = ca_i32(s, so) == a1;
    o->amount = a1; o->max = mx; o->min = a1 < 10 ? a1 : 10;   /* the game's minimum is $10; mx >= a1 */
    o->amt1 = ctrl + 0x68; o->amt2 = step + so;
    return 1;
}

static int ca_same_picker(const struct ca_pick *a, const struct ca_pick *b) {
    return a->ctrl == b->ctrl && a->mode == b->mode && a->step == b->step && a->amt2 == b->amt2;
}

#define CA_RIGHT 0x20u
#define CA_LEFT 0x80u
#define CA_L2 0x100u
#define CA_R2 0x200u
#define CA_L1 0x400u
#define CA_R1 0x800u
#define CA_MASK (CA_LEFT | CA_RIGHT | CA_L1 | CA_R1 | CA_L2 | CA_R2)
#define CA_HOLD_MS 320
#define CA_REPEAT_MS 75
#define CA_TRIG_ON 100
#define CA_TRIG_OFF 60

struct ca_buttons {
    int left_trigger, right_trigger, held;
    int64_t next_ms;
};

/* One direction and one size at a time. Wait for the game to finish each
   step before accepting the next one. A release during the wait still
   resets the hold timer. */
static int ca_input(struct ca_buttons *keys, uint32_t buttons, uint8_t l2, uint8_t r2,
                    int64_t now, int waiting) {
    keys->left_trigger = l2 >= (keys->left_trigger ? CA_TRIG_OFF : CA_TRIG_ON);
    keys->right_trigger = r2 >= (keys->right_trigger ? CA_TRIG_OFF : CA_TRIG_ON);
    uint32_t b = buttons & (CA_LEFT | CA_RIGHT | CA_L1 | CA_R1);
    if (keys->left_trigger) b |= CA_L2;
    if (keys->right_trigger) b |= CA_R2;
    int step;
    switch (b) {
        case CA_LEFT:  step = -1; break;
        case CA_RIGHT: step = 1; break;
        case CA_L1:    step = -100; break;
        case CA_R1:    step = 100; break;
        case CA_L2:    step = -1000; break;
        case CA_R2:    step = 1000; break;
        default: keys->held = 0; return 0;
    }
    if (waiting) return 0;
    if (step != keys->held) {
        keys->held = step;
        keys->next_ms = now + CA_HOLD_MS;
    } else {
        if (now < keys->next_ms) return 0;
        if (now - keys->next_ms >= CA_REPEAT_MS) keys->next_ms = now;
        keys->next_ms += CA_REPEAT_MS;
    }
    return step;
}

static int32_t ca_target(const struct ca_pick *p, int step) {
    if (!p->in_sync || (step < 0 && !p->can_dec) || (step > 0 && !p->can_inc)) return p->amount;
    int64_t target = (int64_t)p->amount + step;
    if (target < p->min) return p->min;
    if (target > p->max) return p->max;
    return (int32_t)target;
}

#endif
