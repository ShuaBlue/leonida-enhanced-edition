# OnionHEN (vendored part)

The radio player (`src/radio`) links four libraries of OnionHEN by aydencharles (GPL-3.0, `LICENSE` here):
libonion_proc, libonion_platform, libonion_elfldr and libNineS, plus cJSON (MIT, used by libonion_platform).

Source: https://github.com/aydencharles/onionHEN at commit 570dc82ba69c46621f1c22ffbcb9d1c8d1a00bc4
(2026-10-02, "feat(hijacker): add 13.xx allproc offsets from kstuff"). Upstream later replaced its public history
with a closed-source commit, so this copy keeps the build working from this repository alone.

Taken unchanged from that commit: `LICENSE`, `source/cmake/OnionTarget.cmake`, `source/include`, `source/libonion_proc`,
`source/libonion_platform`, `source/libonion_elfldr`, `source/libNineS`, `source/i18n` (notification texts libonion_platform compiles in), `source/platform/ps5/stubs` and
`third_party/cjson`. Changed: `source/CMakeLists.txt`, trimmed to those libraries plus the radio player, without the
version header target.
