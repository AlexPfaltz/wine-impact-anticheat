#!/usr/bin/env bash
# Unpack a Wine runner built by this project (CI artifact or scripts/build-wine.sh).
#   scripts/install-wine.sh [wine-impact-*.tar.xz]      destination: $WINE_HOME (default ~/Games/wine-impact)
# Without an argument the newest wine-impact-*.tar.xz from ~/Downloads or the current directory is used.
set -euo pipefail
WINE_HOME="${WINE_HOME:-$HOME/Games/wine-impact}"
ARCHIVE="${1:-$(ls -t ~/Downloads/wine-impact-*.tar.xz ./wine-impact-*.tar.xz 2>/dev/null | head -1 || true)}"
[ -f "${ARCHIVE:-}" ] || { echo "archive not found; usage: $0 wine-impact-<label>.tar.xz" >&2; exit 1; }

echo "== $ARCHIVE -> $WINE_HOME"
rm -rf "$WINE_HOME.new"; mkdir -p "$WINE_HOME.new"
tar -xJf "$ARCHIVE" -C "$WINE_HOME.new"           # archive root: bin/ lib/ share/
[ -x "$WINE_HOME.new/bin/wine" ] || { echo "bin/wine missing in the archive" >&2; exit 1; }
rm -rf "$WINE_HOME"; mv "$WINE_HOME.new" "$WINE_HOME"

NT="$(find "$WINE_HOME" -path '*x86_64-windows/ntoskrnl.exe' -print -quit)"
if [ -n "$NT" ] && grep -aqE 'IMPACT_OVERLAY_V1|wine_process_monitor' "$NT"; then echo "ntoskrnl patch: present"
else echo "WARNING: ntoskrnl.exe does not look patched - the anti-cheat will not start" >&2; fi
"$WINE_HOME/bin/wine" --version
echo "Wine runner: $WINE_HOME   (point any launcher / WINEPREFIX tooling at it)"
