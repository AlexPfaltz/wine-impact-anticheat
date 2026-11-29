#!/usr/bin/env bash
# Prepares a Wine prefix for Allods Online (VK Play GameCenter) on Linux. Safe to re-run;
# run it again after the game is installed (turns MSAA off in global.cfg).
set -euo pipefail
WINE_HOME="${WINE_HOME:-$HOME/Games/wine-impact}"
WINE="$WINE_HOME/bin/wine"; WINESERVER="$WINE_HOME/bin/wineserver"
export WINEPREFIX="${WINEPREFIX:-$HOME/Games/allods-prefix}" WINEARCH=win64
export LANG=ru_RU.UTF-8 LC_ALL=ru_RU.UTF-8
INSTALLER="$HOME/Games/installers/AllodsLoader.exe"
INSTALLER_URL=https://static.gc.vkplay.ru/AllodsLoader.exe
GAME_CFG="$WINEPREFIX/drive_c/VK Play/Аллоды Онлайн/Personal/global.cfg"

[ -x "$WINE" ] || { echo "Patched Wine not found: $WINE. Build or install it first (see top-level README)." >&2; exit 1; }

echo "== Prefix $WINEPREFIX"
if [ ! -d "$WINEPREFIX" ]; then "$WINE" wineboot --init; "$WINESERVER" -w; fi

echo "== DXVK (D3D11 -> Vulkan)"
if [ ! -f "$WINEPREFIX/drive_c/windows/system32/dxgi.dll" ]; then
  if command -v winetricks >/dev/null; then winetricks -q dxvk
  else echo "winetricks not found: install DXVK by hand (https://github.com/doitsujin/dxvk/releases -> setup_dxvk.sh install)" >&2; exit 1; fi
fi

echo "== VK Play GameCenter installer"
GC_EXE="$WINEPREFIX/drive_c/users/$USER/AppData/Local/GameCenter/GameCenter.exe"
if [ ! -f "$GC_EXE" ]; then
  [ -f "$INSTALLER" ] || { mkdir -p "$(dirname "$INSTALLER")"; curl -L --fail -o "$INSTALLER" "$INSTALLER_URL"; }
  echo "GameCenter is not installed yet. Run the installer, log in to VK Play and download the game (~17 GB):"
  echo "  WINEPREFIX=\"$WINEPREFIX\" LANG=ru_RU.UTF-8 \"$WINE\" \"$INSTALLER\""
fi

echo "== Game settings"
if [ -f "$GAME_CFG" ]; then
  sed -i -e 's/^gfx_antialias=.*/gfx_antialias=0/' "$GAME_CFG"; grep -a '^gfx_antialias=' "$GAME_CFG"
else echo "global.cfg appears after the first game start; run this script again then (optional template: games/allods/global.cfg)"; fi
echo "Done. Start: $(dirname "$0")/start.sh"
