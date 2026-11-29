#!/usr/bin/env bash
# Apply the anti-cheat patches to a Wine source tree.
#   apply-patches.sh <wine-tree> [auto|11.0|adaptive] [report-dir]
#
#   11.0      fixed patches from patches/11.0 (git apply). Verified: full Wine 11.0 builds and runs games.
#   adaptive  patchkit + patches/adaptive (context patches + code inserted by function name).
#             For other Wine versions / forks. Experimental: check the report.
#   auto      11.0 if the tree's VERSION is 11.0[.x], otherwise adaptive.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
TREE="$(cd "${1:?usage: apply-patches.sh <wine-tree> [auto|11.0|adaptive] [report-dir]}" && pwd)"
SET="${2:-auto}"; REPORT="${3:-}"

if [ "$SET" = auto ]; then
  VER="$(sed -n 's/^Wine version //p' "$TREE/VERSION" 2>/dev/null | head -1)"
  case "$VER" in 11.0|11.0.*) SET=11.0 ;; *) SET=adaptive ;; esac
  echo ">> Wine '${VER:-unknown}': patch set = $SET" >&2
fi

case "$SET" in
  11.0)
    for p in ntoskrnl-impactdrv ntdll-platform-role; do
      echo ">> git apply patches/11.0/$p.patch" >&2
      git -C "$TREE" apply --whitespace=fix "$HERE/patches/11.0/$p.patch" \
        || { echo "::error::$p.patch does not apply - this is not plain Wine 11.0; use the adaptive set" >&2; exit 1; }
    done ;;
  adaptive)
    ARGS=(apply --tree "$TREE")
    if [ -n "$REPORT" ]; then mkdir -p "$REPORT"; ARGS+=(--report "$REPORT/patch-report.md" --diff-out "$REPORT/impact-ntoskrnl.diff"); fi
    python3 "$HERE/scripts/patchkit.py" "${ARGS[@]}" ;;
  *) echo "unknown patch set: $SET (auto|11.0|adaptive)" >&2; exit 1 ;;
esac
