/* The game's memory through the SDK's kernel_proc_copyout / kernel_proc_copyin, one page per call.
   When mdbg refuses a call, the SDK (v0.42 to v0.50) walks the page tables itself and clips each piece to the whole
   length instead of to what is left. A call across a page boundary then copies too much: past our buffer on a read,
   over the game's next bytes on a write (crt/kernel_procio.c; the icon pixels hit it on 2026-12-09). A call inside one
   4 KB page cannot. */
#ifndef LEONIDA_PROC_RW_H
#define LEONIDA_PROC_RW_H

static int proc_rw(pid_t pid, uint64_t va, void *buf, size_t len, int wr) {
    uint8_t *p = buf;
    for (size_t c; len; va += c, p += c, len -= c) {
        c = 0x1000 - (size_t)(va & 0xFFF);
        if (c > len) c = len;
        if (wr ? kernel_proc_copyin(pid, p, (intptr_t)va, c) : kernel_proc_copyout(pid, (intptr_t)va, p, c)) return -1;
    }
    return 0;
}
#endif
