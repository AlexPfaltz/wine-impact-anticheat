#!/usr/bin/env bash
# Build from a (patched) Wine tree.   build.sh <wine-tree> <out-dir> <mode> [label]
#   mode=ntoskrnl : only ntoskrnl.exe            -> <out>/ntoskrnl.exe
#   mode=wine     : the whole Wine, installed    -> <out>/wine-impact-<label>.tar.xz  (ready-to-use runner)
# Every phase writes its own log into <out>; on a failure the first errors are printed.
set -euo pipefail
TREE="$(cd "${1:?usage: build.sh <wine-tree> <out-dir> <ntoskrnl|wine> [label]}" && pwd)"
mkdir -p "${2:?out-dir}"; OUT="$(cd "$2" && pwd)"; MODE="${3:-ntoskrnl}"; LABEL="${4:-wine}"
JOBS="$(nproc)"; cd "$TREE"

phase() {   # phase <name> <command...> : run with its own log, show the useful part on failure
  local name="$1"; shift; echo "::group::$name"
  if ! "$@" > "$OUT/$name.log" 2>&1; then
    echo "::endgroup::"; echo "===== $name FAILED - first errors (full log: $name.log in the report artifact) ====="
    grep -nE 'error|Error [0-9]|undefined reference|redefinition|No rule to make' "$OUT/$name.log" | head -60 || true
    echo "----- last 25 lines -----"; tail -25 "$OUT/$name.log"
    echo "::error::$name failed"; exit 1
  fi
  tail -3 "$OUT/$name.log"; echo "::endgroup::"
}

# forks that do not commit the generated configure (e.g. Proton's wine) need autoreconf
[ -x ./configure ] || phase autoreconf autoreconf -fi

export CFLAGS="-O2 -g0" CROSSCFLAGS="-O2 -g0"            # no debug info: ~10x smaller install
OPTS=(--disable-tests)
if grep -q -- '--enable-archs' configure; then
  [ "$MODE" = wine ] && OPTS+=(--enable-archs=i386,x86_64) || OPTS+=(--enable-archs=x86_64)
else OPTS+=(--enable-win64); fi
if [ "$MODE" = ntoskrnl ]; then
  OPTS+=(--without-x --without-gphoto2 --without-cups --without-pulse --without-oss --without-alsa
         --without-sane --without-usb --without-unwind --without-vulkan --without-fontconfig --without-capi)
else
  OPTS+=(--prefix=/usr)
fi
phase configure ./configure "${OPTS[@]}" ${EXTRA_CONFIGURE:-}

PE=lib/wine/x86_64-windows/ntoskrnl.exe
if [ "$MODE" = ntoskrnl ]; then
  T=dlls/ntoskrnl.exe/x86_64-windows/ntoskrnl.exe
  phase make make -j"$JOBS" "$T"
  cp -v "$T" "$OUT/ntoskrnl.exe"; BIN="$OUT/ntoskrnl.exe"
  # The server-call/wait probes live in dlls/ntdll/unix/*.c, which wine compiles into
  # the unixlib module ntdll.so (host ELF loaded by every wine process), NOT into the
  # PE ntdll.dll. Per tools/makedep.c output_unix_lib() the target is <module-dir>/ntdll.so;
  # older layouts used an arch-prefixed dir, so probe a couple of names (no phase(): it exits on failure).
  for T2 in dlls/ntdll/ntdll.so dlls/ntdll/x86_64-unix/ntdll.so; do
    if make -j"$JOBS" "$T2" >> "$OUT/ntdll-so.log" 2>&1; then break; fi
  done
  U="$(find dlls/ntdll -name ntdll.so -print -quit)"
  if [ -n "$U" ]; then cp -v "$U" "$OUT/ntdll.so"; else
    echo "::warning::ntdll.so unixlib module not produced by this wine version"
  fi
else
  phase make make -j"$JOBS"
  ROOT="$OUT/root"; rm -rf "$ROOT"
  phase install make install DESTDIR="$ROOT"
  BIN="$ROOT/usr/$PE"; [ -f "$BIN" ] || BIN="$(find "$ROOT" -path '*x86_64-windows/ntoskrnl.exe' -print -quit)"
fi

grep -aqE 'IMPACT_OVERLAY_V1|wine_process_monitor' "$BIN" && echo "OK: patch marker present in $BIN" \
  || echo "::warning::patch marker not found in $BIN - the anti-cheat will not start; check patch-report.md"
if [ "$MODE" = ntoskrnl ] && [ -f "$OUT/ntdll.so" ]; then
  grep -aq 'IMPACT_NTDLL_DIAG_V1' "$OUT/ntdll.so" && echo "OK: diag marker present in $OUT/ntdll.so" \
    || echo "::warning::diag marker not found in $OUT/ntdll.so - probes missing from this build"
fi

if [ "$MODE" = wine ]; then
  ROOT="$OUT/root"
  echo "::group::package"
  # Check disk space before packaging
  DISK_AVAIL=$(df --output=avail -B1 "$OUT" | tail -1)
  echo ">> Disk space available: $(( DISK_AVAIL / 1024 / 1024 )) MB"
  echo ">> Wine install size: $(du -sh "$ROOT/usr" | cut -f1)"
  XZ_OPT='-T0 -6' tar -C "$ROOT/usr" -cJf "$OUT/wine-impact-$LABEL.tar.xz" . 2>&1 | tee "$OUT/package.log"
  TAR_EXIT=${PIPESTATUS[0]}
  if [ "$TAR_EXIT" -ne 0 ]; then
    echo "::endgroup::"
    echo "===== tar packaging FAILED (exit code $TAR_EXIT) ====="
    echo ">> Disk space available: $(( DISK_AVAIL / 1024 / 1024 )) MB"
    echo ">> Wine install size: $(du -sh "$ROOT/usr" 2>/dev/null | cut -f1 || echo 'unknown')"
    echo "::error::tar packaging failed with exit code $TAR_EXIT"
    exit 1
  fi
  rm -rf "$ROOT"
  ls -lh "$OUT/wine-impact-$LABEL.tar.xz"
  echo "::endgroup::"
fi
