/* The wheel icon's in-game hook (radioinject/icon.c) with the game's functions replaced: one text lookup makes the image
   and the helper, the helper waits for the pixels, every lookup goes on to the cave behind the hook. */
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include "radioinject/icon.c"

struct IC IC;
volatile struct IN IN;
static struct { u64 vt; u32 count; } image;
static int factories, textures, threads, sleeps, lookups, no_image, no_thread;
static pthread_t helper;
u64 FACTORY(u64 a, u64 b, u64 *desc, u64 c, u64 d, u64 e) {
    assert(a == 1 && b == 1 && *desc == 0x8000000080ull && !c && !d && !e);
    factories++;
    return no_image ? 0 : (u64)&image;
}
u64 GETTEX(u64 img, u64 tm) { assert(img == (u64)&image && tm == 77 && IC.req == 3); textures++; return 0x7E8; }
static int create(u64 *tid, void *attr, void *(*fn)(void *), void *arg) {
    assert(!attr && IC.img == (u64)&image);
    if (no_thread) return 11;
    int rc = pthread_create(&helper, NULL, fn, arg);
    threads++; *tid = 1;
    return rc;
}
static int nap(u32 us) { assert(us == 20000); __atomic_add_fetch(&sleeps, 1, __ATOMIC_RELAXED); sched_yield(); return 0; }
static u64 next(u64 ref, u32 key, u64 a3, u64 a4) { lookups++; return ref + key + a3 + a4; }
static void ask(void) { assert(icon_hook(1000, 200, 30, 4) == 1234); }
static void request(void) {
    memset(&IC, 0, sizeof IC); memset(&image, 0, sizeof image); image.count = 1;
    IC.tm = 77; IC.pcreate = (u64)create; IC.req = 1;
}
int main(void) {
    IN.next = next; IN.usleep = nap;
    ask(); assert(!factories && lookups == 1);                                      /* no request: only passed on */
    request(); ask(); ask(); ask();                                                 /* one lookup takes it */
    assert(factories == 1 && threads == 1 && image.count == 2 && IC.done == 1 && IC.img == (u64)&image && lookups == 4);
    while (!__atomic_load_n(&sleeps, __ATOMIC_RELAXED)) sched_yield();
    assert(!textures && IC.done == 1 && !IC.tex);                                   /* no texture before the pixels */
    __atomic_store_n(&IC.req, 3u, __ATOMIC_RELEASE); pthread_join(helper, NULL);
    assert(textures == 1 && IC.done == 3 && IC.tex == 0x7E8);
    ask(); assert(factories == 1 && IC.done == 3);
    request(); ask(); __atomic_store_n(&IC.req, 0u, __ATOMIC_RELEASE); pthread_join(helper, NULL);   /* image refused */
    assert(textures == 1 && IC.done == 1 && !IC.tex);
    request(); no_thread = 1; ask(); assert(IC.done == 4 && IC.img && threads == 2);
    request(); no_image = 1; ask(); assert(IC.done == 4 && !IC.img && threads == 2);
    puts("Wheel icon hook checks passed");
    return 0;
}
