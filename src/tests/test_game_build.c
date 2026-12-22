#include <assert.h>
#include <stdio.h>
#include "game_build.h"
#include "patches.h"
#include "port/world_rows.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static const uint64_t base = 0x400000;
static size_t reads, fail_at, corrupt_at, zero_at;
static FILE *image;

/* Local mode takes the new and old ELF extracts, in that order. The target
   has a 0x4000 file bias for every file-backed load segment. The last text
   page's padding is not file-backed. Test its expected zeros separately. */
static size_t check_rows(const struct pline *lines, size_t count, int deferred) {
    static const char digits[] = "0123456789abcdefABCDEF";
    size_t padding = 0;
    for (size_t i = 0; i < count; i++) {
        const struct pline *l = &lines[i];
        uint64_t end = (uint64_t)l->rva + l->n;
        assert(l->n && l->n <= 2048);
        assert(strlen(l->orig) == 2 * l->n && strspn(l->orig, digits) == 2 * l->n);
        assert(strlen(l->new_) == 2 * l->n && strspn(l->new_, digits) == 2 * l->n);
        for (size_t j = 0; j < COUNT(game_signatures); j++) {
            uint32_t start = game_signatures[j].rva;
            assert(end <= start || l->rva >= start + sizeof game_signatures[j].bytes);
        }
        if ((l->rva >= 0x8EC92CC && end <= 0x8ECC000) ||
            (deferred && l->rva >= 0xE6E1DA8 && end <= 0xE6E4000) ||
            (deferred && l->rva >= 0xE800000 && end <= 0xE840000)) {
            assert(strspn(l->orig, "0") == 2 * l->n);
            padding++;
            continue;
        }
        assert(end <= 0x8EC92CC || (l->rva >= 0xA34C000 && end <= 0xAB34FF6));
        if (!image) continue;
        assert(fseek(image, l->rva + 0x4000, SEEK_SET) == 0);
        for (size_t j = 0; j < l->n; j++) {
            unsigned expected;
            assert(sscanf(l->orig + 2 * j, "%2x", &expected) == 1);
            if (fgetc(image) != (int)expected) {
                fprintf(stderr, "Original byte mismatch at RVA %#x + %zu\n", l->rva, j);
                assert(0);
            }
        }
    }
    return padding;
}

/* The World controls are reference data only. Two fields are populated
   by the game's relocations and have zero placeholders in the file. */
static int uses_shared_data(const struct pline *p) {
    return p == g_names || p == gGY || p == gCRG || p == gCA || p == gSN || p == gSS || p == gNC || p == gMR;
}

static void check_shared(void) {
    size_t total = 0, reserved = 0;
    for (size_t i = 0; i < COUNT(GROUPS); ++i) {
        const struct pgroup *g = &GROUPS[i];
        if (!uses_shared_data(g->l)) continue;
        if (g->l == g_names) {
            assert(g->n == 117);
            for (int j = 0; j < g->n; ++j)
                for (size_t k = 0; k < COUNT(world_rows); ++k)
                    assert(g->l[j].rva != world_rows[k].rva);
        }
        reserved += check_rows(g->l, g->n, 1);
        total += g->n;
    }
    reserved += check_rows(gCFS, COUNT(gCFS), 1);
    total += COUNT(gCFS);
    reserved += check_rows(gDM, COUNT(gDM), 1);
    total += COUNT(gDM);
    assert(total == 163 && reserved == 138);
    assert(COUNT(world_rows) == 15);
    for (size_t i = 0; i < COUNT(world_rows); ++i) {
        struct pline row = world_rows[i];
        if (row.rva == 0xAAC7E09 || row.rva == 0xAACC336) {
            assert(row.n == 8);
            row.orig = "0000000000000000";
        }
        assert(check_rows(&row, 1, 0) == 0);
    }
    printf("Shared settings, filter and dismemberment: %zu file rows, %zu runtime reservations. "
           "%zu isolated World rows checked%s\n", total - reserved, reserved, COUNT(world_rows),
           image ? " with target file" : "");
}

static void check_port(void) {
    size_t groups = 0, rows = 0, padding = 0;
    assert(!ported(NULL));
    assert(!supported_setting(&(struct pgroup){"Unknown", 0, 0, NULL}));
    assert(!supported_setting(&(struct pgroup){"Weather fix", 0, 1, NULL}));
    assert(COUNT(GROUPS) == 38);
    assert(ported(g_names) && ported(gGY) && ported(gSN) && ported(gSS));
    size_t active = 0;
    for (size_t i = 0; i < COUNT(GROUPS); i++) {
        const struct pgroup *g = &GROUPS[i];
        assert(supported_setting(g));
        if (!g->n) {
            assert(!g->l);
            continue;
        }
        active++;
        if (uses_shared_data(g->l)) continue;
        assert(g->n > 0);
        padding += check_rows(g->l, g->n, 0);
        groups++;
        rows += g->n;
    }
    assert(groups == 28 && rows == 137);
    assert(active + ported(gCFS) + ported(gDM) == COUNT(PORTED));
    padding += check_rows(gHZK, COUNT(gHZK), 0);
    padding += check_rows(g3_xml, COUNT(g3_xml), 0);
    printf("%zu candidate groups, %zu rows, %zu pacing and %zu alternate vignette rows checked\n",
           groups, rows, COUNT(gHZK), COUNT(g3_xml));
    if (image)
        printf("%zu rows matched target ELF, %zu padding rows expect zeros in memory\n",
               rows + COUNT(gHZK) + COUNT(g3_xml) - padding, padding);
    check_shared();
}

static int read_bytes(uint64_t va, void *dst, size_t n) {
    size_t i = reads++;
    assert(i < sizeof game_signatures / sizeof game_signatures[0]);
    assert(va == base + game_signatures[i].rva && n == sizeof game_signatures[i].bytes);
    if (i == fail_at) return -1;
    if (image) {
        /* Both local ELF extracts have a file offset of 0x4000 for text RVA 0. */
        assert(fseek(image, (long)(va - base + 0x4000), SEEK_SET) == 0);
        if (fread(dst, 1, n, image) != n) return -1;
    } else {
        memcpy(dst, game_signatures[i].bytes, n);
    }
    if (i == corrupt_at) ((uint8_t *)dst)[n - 1] ^= 1;
    if (i == zero_at) memset(dst, 0, n);
    return 0;
}

int main(int argc, char **argv) {
    const size_t count = COUNT(game_signatures);
    check_port();
    fail_at = corrupt_at = zero_at = count;
    assert(game_title_known("PPSA38500") && game_title_known("PPSA01547") && game_title_known("PPSA29660"));
    assert(!game_title_known("PPSA3850") && !game_title_known("CUSA38500") && !game_title_known(""));
    assert(game_build_check(0, read_bytes) == GAME_UNREADABLE && reads == 0);
    assert(game_build_check(base, read_bytes) == GAME_MATCH && reads == count);
    for (size_t i = 0; i < count; i++) {
        reads = 0;
        fail_at = i;
        assert(game_build_check(base, read_bytes) == GAME_UNREADABLE && reads == i + 1);
        fail_at = count;
        reads = 0;
        corrupt_at = i;
        assert(game_build_check(base, read_bytes) == GAME_MISMATCH && reads == i + 1);
        corrupt_at = count;
        reads = 0;
        zero_at = i;   /* an all-zero window is a page not loaded yet: retried, never a mismatch */
        assert(game_build_check(base, read_bytes) == GAME_UNREADABLE && reads == i + 1);
        zero_at = count;
    }
    assert(argc == 1 || argc == 3);
    for (int i = 1; i < argc; i++) {
        image = fopen(argv[i], "rb");
        assert(image);
        reads = 0;
        assert(game_build_check(base, read_bytes) == (i == 1 ? GAME_MATCH : GAME_MISMATCH));
        if (i == 1) check_port();
        fclose(image);
    }
    puts("game build checks passed");
    return 0;
}
