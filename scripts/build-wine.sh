#!/usr/bin/env bash
# Local build: fetch Wine, apply the patches, build, install into $WINE_HOME.
#   scripts/build-wine.sh [source] [mode] [patch-set]
#     source     11.0 (default) | version | tarball URL | repo@tag      (see scripts/fetch-wine.sh)
#     mode       wine (default, full runner) | ntoskrnl (only ntoskrnl.exe, not installed)
#     patch-set  auto (default) | 11.0 | adaptive
# Build dependencies: see "Install build dependencies" in .github/workflows/build-wine.yml
# (Debian/Ubuntu: mingw-w64, bison, flex, autoconf, gcc-multilib, X11/Wayland/Vulkan/freetype/gnutls dev packages).
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SPEC="${1:-11.0}"; MODE="${2:-wine}"; SET="${3:-auto}"
WORK="${WORK_DIR:-$HOME/Games/src}"; OUT="$WORK/out"; mkdir -p "$OUT"

TREE="$(DEST="$WORK/wine-src" "$HERE/scripts/fetch-wine.sh" "$SPEC" | tail -1)"
LABEL="$(basename "$TREE")"; [ "$TREE" = "$WORK/wine-src" ] && LABEL="$(echo "$SPEC" | tr -c 'A-Za-z0-9._-' '_')"
"$HERE/scripts/apply-patches.sh" "$TREE" "$SET" "$OUT"
"$HERE/scripts/build.sh" "$TREE" "$OUT" "$MODE" "$LABEL"

if [ "$MODE" = wine ]; then "$HERE/scripts/install-wine.sh" "$OUT/wine-impact-$LABEL.tar.xz"
else echo "Done: $OUT/ntoskrnl.exe  (install: scripts/deploy.sh $OUT/ntoskrnl.exe /path/to/runtime)"; fi
