#!/usr/bin/env bash
# Install a built ntoskrnl.exe into a Wine / Proton / Proton-GE / PortProton runtime.
#   deploy.sh /path/to/ntoskrnl.exe /path/to/runtime-root [/path/to/ntdll.so]
#   (or WINE_DIR=/path/to/runtime-root)
# The runtime MUST be the same Wine build the file was compiled from (wine-server protocol / ntdll ABI).
set -euo pipefail
SRC="${1:-}"; ROOT="${2:-${WINE_DIR:-}}"; NTDLL_SRC="${3:-}"
[ -f "$SRC" ] || { echo "usage: $0 /path/to/ntoskrnl.exe /path/to/wine-root" >&2; exit 1; }
[ -d "$ROOT" ] || { echo "runtime directory not found: '$ROOT' (pass it as 2nd argument or WINE_DIR)" >&2; exit 1; }

TARGET=""
for c in lib/wine/x86_64-windows lib64/wine/x86_64-windows files/lib/wine/x86_64-windows files/lib64/wine/x86_64-windows; do
  [ -f "$ROOT/$c/ntoskrnl.exe" ] && { TARGET="$ROOT/$c/ntoskrnl.exe"; break; }
done
[ -n "$TARGET" ] || TARGET="$(find "$ROOT" -path '*x86_64-windows/ntoskrnl.exe' -print -quit)"
[ -n "$TARGET" ] || { echo "no x86_64-windows/ntoskrnl.exe found under $ROOT" >&2; exit 1; }

BACKUP="$TARGET.bak.$(date +%Y%m%d_%H%M%S)"
cp -v "$TARGET" "$BACKUP"; cp -v "$SRC" "$TARGET"
grep -aqE "IMPACT_OVERLAY_V1|wine_process_monitor" "$TARGET" && echo "OK: patched build installed: $TARGET" || echo "WARN: overlay marker not found in $TARGET"
echo "size: $(stat -c%s "$TARGET" 2>/dev/null || stat -f%z "$TARGET") bytes;  restore: cp '$BACKUP' '$TARGET'"

if [ -n "$NTDLL_SRC" ]; then
  [ -f "$NTDLL_SRC" ] || { echo "ntdll source not found: $NTDLL_SRC" >&2; exit 1; }
  # the unixlib module (client-side server call/wait code) is a host ELF: x86_64-unix/ntdll.so
  NT=""
  for c in lib/wine/x86_64-unix lib64/wine/x86_64-unix files/lib/wine/x86_64-unix files/lib64/wine/x86_64-unix; do
    [ -f "$ROOT/$c/ntdll.so" ] && { NT="$ROOT/$c/ntdll.so"; break; }
  done
  [ -n "$NT" ] || NT="$(find "$ROOT" -path '*x86_64-unix/ntdll.so' -print -quit)"
  [ -n "$NT" ] || { echo "no x86_64-unix/ntdll.so found under $ROOT" >&2; exit 1; }
  NB="$NT.bak.$(date +%Y%m%d_%H%M%S)"
  cp -v "$NT" "$NB"; cp -v "$NTDLL_SRC" "$NT"
  grep -aq 'IMPACT_NTDLL_DIAG_V1' "$NT" && echo "OK: diag ntdll installed: $NT" || echo "WARN: diag marker not found in $NT"
  echo "size: $(stat -c%s "$NT" 2>/dev/null || stat -f%z "$NT") bytes;  restore: cp '$NB' '$NT'"
fi
