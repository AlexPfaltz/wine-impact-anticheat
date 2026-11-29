#!/usr/bin/env bash
# Fetch a Wine source tree from ONE free-form spec (argument or $WINE_SOURCE):
#   11.19  |  wine-11.19                              upstream release from dl.winehq.org
#   https://host/path/wine.tar.xz  (.tgz .zip ...)    tarball
#   https://github.com/owner/repo@TAG_OR_BRANCH       git repo @ ref (owner/repo@ref works too)
#                                                     the Wine tree is found automatically: repo root,
#                                                     or a submodule (e.g. "wine" in proton-ge-custom)
# Prints the tree path on the last line; writes tree= and label= to $GITHUB_OUTPUT.  DEST=/tmp/wine-src
set -euo pipefail
SPEC="${1:-${WINE_SOURCE:-11.19}}"; DEST="${DEST:-/tmp/wine-src}"
rm -rf "$DEST"; mkdir -p "$DEST"; TREE="$DEST"
log() { echo ">> $*" >&2; }
unpack() {
  case "$1" in
    *.zip) rm -rf "$DEST.zip"; unzip -q "$1" -d "$DEST.zip"; rmdir "$DEST"; mv "$DEST.zip"/* "$DEST" ;;
    *)     tar -xf "$1" -C "$DEST" --strip-components=1 ;;
  esac
}

if [[ "$SPEC" =~ ^(wine-)?([0-9]+\.[0-9]+(\.[0-9]+)?(-rc[0-9]+)?)$ ]]; then
  V="${BASH_REMATCH[2]}"; MAJOR="${V%%.*}"; OK=0; LABEL="wine-$V"
  for dir in "${MAJOR}.x" "${MAJOR}.0"; do            # development releases: N.x, stable: N.0
    URL="https://dl.winehq.org/wine/source/${dir}/wine-${V}.tar.xz"; log "trying $URL"
    curl -fsSL --retry 3 -o /tmp/wine-src.tar.xz "$URL" && { OK=1; break; }
  done
  if [ "$OK" != 1 ]; then                              # fallback: release tag on the GitHub mirror
    URL="https://github.com/wine-mirror/wine/archive/refs/tags/wine-${V}.tar.gz"; log "trying $URL"
    curl -fsSL --retry 3 -o /tmp/wine-src.tar.xz "$URL" && OK=1      # tar detects gzip itself
  fi
  [ "$OK" = 1 ] || { echo "::error::wine-${V} not found on dl.winehq.org or github.com/wine-mirror/wine" >&2; exit 1; }
  unpack /tmp/wine-src.tar.xz; rm -f /tmp/wine-src.tar.xz
elif [[ "$SPEC" =~ \.(tar\.(xz|gz|bz2)|tgz|zip)$ ]]; then
  LABEL="$(basename "$SPEC")"; F="/tmp/wine-src.${SPEC##*.}"
  curl -fsSL --retry 3 -o "$F" "$SPEC"; unpack "$F"; rm -f "$F"
else
  REPO="${SPEC%@*}"; REF="${SPEC##*@}"; [ "$REPO" = "$SPEC" ] && REF=HEAD        # no '@' -> default branch
  case "$REPO" in http*|git@*|file:*|/*) ;; *) REPO="https://github.com/$REPO" ;; esac
  LABEL="$(basename "${REPO%.git}")-$REF"
  log "git: $REPO @ $REF"
  git init -q "$DEST"; git -C "$DEST" remote add origin "$REPO"
  git -C "$DEST" fetch -q --depth 1 origin "$REF"; git -C "$DEST" checkout -q FETCH_HEAD
  if [ ! -f "$DEST/dlls/ntoskrnl.exe/ntoskrnl.c" ] && [ -f "$DEST/.gitmodules" ]; then
    mapfile -t PATHS < <(git -C "$DEST" config -f .gitmodules --get-regexp '\.path$' | awk '{print $2}')
    for p in wine "${PATHS[@]}"; do                   # prefer a submodule called "wine"
      [[ " ${PATHS[*]} " == *" $p "* ]] || continue
      log "trying submodule $p"
      git -C "$DEST" -c protocol.file.allow=always submodule update -q --init --depth 1 -- "$p" 2>/dev/null \
        || git -C "$DEST" -c protocol.file.allow=always submodule update -q --init -- "$p" || continue
      [ -f "$DEST/$p/dlls/ntoskrnl.exe/ntoskrnl.c" ] && { TREE="$DEST/$p"; break; }
    done
  fi
fi

[ -f "$TREE/dlls/ntoskrnl.exe/ntoskrnl.c" ] || { echo "::error::no Wine tree found (dlls/ntoskrnl.exe/ntoskrnl.c missing) in '$SPEC'" >&2; exit 1; }
LABEL="$(printf '%s' "$LABEL" | tr -c 'A-Za-z0-9._-' '_')"
log "Wine tree: $TREE ($(cat "$TREE/VERSION" 2>/dev/null || echo 'no VERSION file'))  label=$LABEL"
if [ -n "${GITHUB_OUTPUT:-}" ]; then echo "tree=$TREE" >> "$GITHUB_OUTPUT"; echo "label=$LABEL" >> "$GITHUB_OUTPUT"; fi
echo "$TREE"
