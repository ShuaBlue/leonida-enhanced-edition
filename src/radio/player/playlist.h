#ifndef LEONIDA_RADIO_PLAYLIST_H
#define LEONIDA_RADIO_PLAYLIST_H

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "../game_data.h"

/* Keep the playlist with its track when sorting or shuffling. An album may
   itself be called "radio", so the last directory alone cannot identify it. */
struct radio_track { char *path; int folder; };
static inline int radio_track_order(const void *a, const void *b) {
    const struct radio_track *x = a, *y = b;
    return strcmp(x->path, y->path);
}

/* Cut only at complete characters. Tags can already have been truncated by
   their decoder. Escape the game's markup and the folders.txt separator. */
static inline void radio_text(char *dst, size_t capacity, const char *src, int station) {
    size_t n = 0;
    if (!capacity) return;
    while (*src && n + 1 < capacity) {
        unsigned char c = (unsigned char)*src;
        if (c < 0x80) {
            dst[n++] = c < 32 || c == 127 ? ' ' : c == '~' ? '-' : station && c == '|' ? '/' : (char)c;
            src++;
            continue;
        }
        size_t width = c < 0xC2 || c > 0xF4 ? 0 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (n + width >= capacity) break;
        size_t i = 1;
        while (i < width && ((unsigned char)src[i] & 0xC0) == 0x80) i++;
        if (i != width) break;
        unsigned char next = (unsigned char)src[1];
        if ((c == 0xE0 && next < 0xA0) || (c == 0xED && next >= 0xA0) ||
            (c == 0xF0 && next < 0x90) || (c == 0xF4 && next >= 0x90)) break;
        memcpy(dst + n, src, width);
        n += width;
        src += width;
    }
    dst[n] = 0;
}

/* Live broadcast: the song of a folder that is on air t seconds after the start of song pos, and in *t the point in
   it. dur[ord[k]] is the length of the folder's song k: > 0 known, 0 not measured yet, < 0 unreadable (it plays as
   nothing). Only known lengths are used. The song on air without a length resumes in place (*t kept; the caller
   measures that one file first when it can). A later song not measured yet stops the walk and starts from the top:
   measuring them all here would read every such file while the station is silent and takes no commands (issue #12). */
static inline int radio_jump(const double *dur, const int *ord, int n, int pos, double *t) {
    double total = 0;
    int known = 1;
    if (n <= 0) { *t = 0; return 0; }
    if (pos < 0 || pos >= n) pos = 0;
    if (!(*t > 0)) { *t = 0; return pos; }
    for (int k = 0; k < n; k++) {
        double d = dur[ord[k]];
        if (d > 0) total += d; else if (d == 0) known = 0;
    }
    if (known && total > 1 && *t > total) *t -= total * (double)(long long)(*t / total);
    for (int guard = 0; guard < 2 * n; guard++) {
        double d = dur[ord[pos]];
        if (d == 0) { if (guard) *t = 0; return pos; }
        if (d > 0 && *t < d - 1) return pos;
        if (d > 0) *t -= d;
        if (*t < 0) *t = 0;
        pos = (pos + 1) % n;
    }
    *t = 0;
    return pos;
}

/* The payload appends the wheel controls after these lines. */
static inline void radio_title(char dst[RADIO_SONG_SIZE], const char *station, const char *title, const char *artist) {
    char a[23], b[31], c[23];
    radio_text(a, sizeof a, station, 1);
    radio_text(b, sizeof b, title, 0);
    radio_text(c, sizeof c, artist, 0);
    snprintf(dst, RADIO_SONG_SIZE, "%s~n~%s%s%s", a[0] ? a : "Custom", b, c[0] ? "~n~" : "", c);
}

#endif
