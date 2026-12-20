#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "radio/player/playlist.h"

static void check_tracks(void) {
    struct radio_track t[] = {
        {"/mnt/usb0/radio/rock/01.wav", 2},
        {"/data/leonida-ee/radio/radio/01.wav", 1},
        {"/data/leonida-ee/radio/01.wav", 0},
        {"/mnt/ext0/radio/radio/02.wav", 1}
    };
    qsort(t, sizeof t / sizeof *t, sizeof *t, radio_track_order);
    assert(t[0].folder == 0 && !strcmp(t[0].path, "/data/leonida-ee/radio/01.wav"));
    assert(t[1].folder == 1 && t[2].folder == 1 && t[3].folder == 2);
}

static void check_text(void) {
    char s[RADIO_SONG_SIZE];
    radio_title(s, "Bass | Pop", "a~n~b\nc", "artist");
    assert(!strcmp(s, "Bass / Pop~n~a-n-b c~n~artist"));
    radio_title(s, "", "Title", "");
    assert(!strcmp(s, "Custom~n~Title"));
    radio_title(s, "Solo folder", "Song", "");
    assert(!strcmp(s, "Solo folder~n~Song"));

    const char *long_text = "0123456789012345678901234567890123456789";
    radio_title(s, long_text, long_text, long_text);
    assert(strlen(s) == 80);
    radio_text(s, 5, "ab\xe2\x82\xac", 0);
    assert(!strcmp(s, "ab"));
    radio_text(s, 6, "ab\xe2\x82\xac", 0);
    assert(!strcmp(s, "ab\xe2\x82\xac"));
    radio_text(s, 16, "a\xf0\x9f\x8e", 0);
    assert(!strcmp(s, "a"));
    radio_text(s, 16, "S\xed\xa0\x80", 0);
    assert(!strcmp(s, "S"));
    radio_text(s, 16, "\xf0\x9f\x8e\xb5", 0);
    assert(!strcmp(s, "\xf0\x9f\x8e\xb5"));
    radio_text(s, 1, "X", 0);
    assert(!s[0]);
}

int main(void) {
    check_tracks();
    check_text();
    puts("Custom radio playlist tests passed");
    return 0;
}
