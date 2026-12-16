#!/usr/bin/env bash
# Build leonida-ee.elf from this checkout in the build container (Docker), the same way the release workflow does.
#
#   build/build.sh            image (first run: about 2 min), then `make -C src clean all` inside it
#
# The checkout is mounted at /src: paths that end up in the radio player (its DT_RUNPATH) are the same on every
# machine. Output: src/leonida-ee.elf; the SHA-256 and the embedded radio ELFs' fnv1a32 are printed at the end.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMAGE=leonida-ee-build
host() { if command -v cygpath >/dev/null 2>&1; then cygpath -w "$1"; else printf '%s' "$1"; fi; }
export MSYS_NO_PATHCONV=1
docker image inspect "$IMAGE" >/dev/null 2>&1 || docker build -t "$IMAGE" "$(host "$ROOT/build")"
docker rm -f leonida-ee-build >/dev/null 2>&1 || true
docker run --rm --name leonida-ee-build -v "$(host "$ROOT"):/src" -w /src/src "$IMAGE" \
  bash -euo pipefail -c 'make clean >/dev/null && make && sha256sum leonida-ee.elf && ls -l leonida-ee.elf'
