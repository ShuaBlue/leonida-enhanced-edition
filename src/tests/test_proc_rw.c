/* proc_rw.h over a copy of the SDK v0.42 fallback (mdbg refuses every call): nothing outside the buffer or the target
   changes, at any alignment and with small and large pages. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

#define MEM 0x20000u
static uint8_t game[MEM];
static size_t page;
static int hole = -1;                            /* a page number that is not mapped */
static int walk(uint8_t *buf, uint64_t va, size_t len, int wr) {
    size_t plen;
    for (size_t i = 0; i < len; i += plen) {
        if ((int)((va + i) / 0x1000) == hole) return -1;
        plen = page - (va + i) % page;
        if (plen > len) plen = len;              /* the SDK's clip: len, not len - i */
        if (wr) memcpy(game + va + i, buf + i, plen); else memcpy(buf + i, game + va + i, plen);
    }
    return 0;
}
static int kernel_proc_copyout(int pid, intptr_t a, void *b, size_t n) { (void)pid; return walk(b, (uint64_t)a, n, 0); }
static int kernel_proc_copyin(int pid, const void *b, intptr_t a, size_t n) { (void)pid; return walk((void *)(uintptr_t)b, (uint64_t)a, n, 1); }
#include "proc_rw.h"

int main(void) {
    static uint8_t buf[0x10000], before[MEM];
    static const size_t pages[] = { 0x1000, 0x4000, 0x10000 }, lens[] = { 1, 8, 0x18, 0x210, 0x1000, 0x4020 };
    page = 0x1000; memset(buf, 0xEE, sizeof buf);
    kernel_proc_copyout(1, 0xFFC, buf, 8); assert(buf[8] != 0xEE);       /* the fault this is about */
    for (size_t p = 0; p < sizeof pages / sizeof *pages; p++) for (size_t l = 0; l < sizeof lens / sizeof *lens; l++)
        for (uint64_t va = 0x3FE0; va < 0x4010; va += 4) {
            page = pages[p];
            for (uint32_t i = 0; i < MEM; i++) game[i] = (uint8_t)(i * 7 + (i >> 8));
            memset(buf, 0xEE, sizeof buf);
            assert(!proc_rw(1, va, buf, lens[l], 0) && !memcmp(buf, game + va, lens[l]));
            for (size_t i = lens[l]; i < sizeof buf; i++) assert(buf[i] == 0xEE);
            memcpy(before, game, MEM); memset(buf, 0xEE, sizeof buf); memset(before + va, 0xEE, lens[l]);
            assert(!proc_rw(1, va, buf, lens[l], 1) && !memcmp(game, before, MEM));
        }
    hole = 5; page = 0x1000; assert(proc_rw(1, 0x4FF0, buf, 0x20, 0) == -1);
    puts("Process read and write checks passed");
    return 0;
}
