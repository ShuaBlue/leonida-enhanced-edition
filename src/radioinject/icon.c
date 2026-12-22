/* VI-Patch Custom radio: own wheel icon (RADIO-INJECT.md sec. 7). One-shot hook at the game's text lookup 0x1E19C40 (runs
 * on the thread that asks for text = a game UI thread, not the audio thread), in front of IN.next: the payload names cave,
 * or the name capture cave while that still waits for Custom's name.
 * Request 1: one 128x128 RGBA image from the game's UI image factory (RVA 0x8E418B0 = RawImage::Create(format 1, 1 mip,
 *   &{w 128, h 128}, use 0, heap 0, sync 0)), kept alive (+1 on its count at +8), stored in IC.img, and ONE helper thread
 *   (libkernel pthread_create, address from the payload). The image has no GPU texture yet (+0x10 = 0): the helper sleeps
 *   until the payload has filled its pixels, so the whole picture needs a single text lookup.
 * Request 3 (pixels are in): the helper calls the image's GetTexture (RVA 0x8E51250, vtable slot 22) with the UI texture
 *   manager (IC.tm). The manager names its render thread at +0x48. 0, as in every console log: the texture is made on
 *   the calling thread. Another thread: the call queues the texture and WAITS until that thread has made it, so it must
 *   never run on a game thread (the render thread may be waiting for that thread): only our own helper calls it.
 * Request 0 (the image is not as expected): the helper ends.
 * Game facts from the user's notes and our dump decode; our own code. Code pages are execute-only: no constants in memory.
 */
typedef unsigned int u32; typedef unsigned long long u64;

struct IC {                         /* bss 0xE6E2E50 (RVA), 0x28 bytes (0xE6E2E78 = RI_BLANK_ST) */
    u32 req;                        /* +0x00 payload: 1 = make the image, 3 = make its texture, 0 = drop it; hook: 2 = 1 taken */
    u32 done;                       /* +0x04 hook: 1 = image made, helper waiting, 4 = no image or no helper; helper: 3 */
    u64 img;                        /* +0x08 hook: the image (0 = factory failed) */
    u64 tm;                         /* +0x10 payload: the UI texture manager */
    u64 pcreate;                    /* +0x18 payload: libkernel pthread_create */
    u64 tex;                        /* +0x20 helper: GetTexture result (0 = failed) */
};
struct IN {                         /* own block 0xE802CA0 (RVA), 0x10 bytes, payload */
    u64 (*next)(u64 ref, u32 key, u64 a3, u64 a4);   /* +0x00 the cave behind this hook */
    int (*usleep)(u32 us);                           /* +0x08 libkernel sceKernelUsleep */
};
extern struct IC IC __attribute__((visibility("hidden")));
extern volatile struct IN IN __attribute__((visibility("hidden")));
extern u64 FACTORY(u64 a, u64 b, u64 *desc, u64 c, u64 d, u64 e) __attribute__((visibility("hidden")));
extern u64 GETTEX(u64 img, u64 tm) __attribute__((visibility("hidden")));

static void *icon_worker(void *arg) {
    volatile struct IC *c = &IC;
    u32 r;
    (void)arg;
    while ((r = __atomic_load_n(&c->req, __ATOMIC_ACQUIRE)) == 2) IN.usleep(20000);
    if (r == 3) {
        c->tex = GETTEX(c->img, c->tm);
        __atomic_store_n(&c->done, 3u, __ATOMIC_RELEASE);
    }
    return 0;
}

__attribute__((section(".text.0hook"))) u64 icon_hook(u64 ref, u32 key, u64 a3, u64 a4) {
    volatile struct IC *c = &IC;
    if (c->req == 1 && __atomic_exchange_n(&c->req, 2u, __ATOMIC_ACQ_REL) == 1) {
        u64 desc = (0x80ull << 32) | 0x80ull, tid = 0;         /* {u32 w = 128, u32 h = 128} */
        int (*pc)(u64 *, void *, void *(*)(void *), void *) = (int (*)(u64 *, void *, void *(*)(void *), void *))c->pcreate;
        u64 img = FACTORY(1, 1, &desc, 0, 0, 0);
        if (img) __atomic_add_fetch((volatile u32 *)(img + 8), 1u, __ATOMIC_ACQ_REL);   /* ours: never released */
        c->img = img;                                          /* before the helper starts: it reads it */
        __atomic_store_n(&c->done, img && !pc(&tid, 0, icon_worker, 0) ? 1u : 4u, __ATOMIC_RELEASE);
    }
    return IN.next(ref, key, a3, a4);
}
