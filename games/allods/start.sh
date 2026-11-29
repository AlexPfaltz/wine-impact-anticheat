#!/usr/bin/env bash
# Starts VK Play GameCenter with the patched Wine (ntoskrnl with impactdrv support).
set -euo pipefail
WINE_HOME="${WINE_HOME:-$HOME/Games/wine-impact}"
export WINEPREFIX="${WINEPREFIX:-$HOME/Games/allods-prefix}"
export WINEFSYNC=1                       # use WINEESYNC=1 instead if your kernel has no fsync
export LANG=ru_RU.UTF-8 LC_ALL=ru_RU.UTF-8
# export WINEDEBUG=-all  DXVK_HUD=fps

# stop an old wineserver (it may still run the stock ntoskrnl)
"$WINE_HOME/bin/wineserver" -k 2>/dev/null || true; sleep 2
# bring the anti-cheat driver up before the launcher starts
"$WINE_HOME/bin/wine" sc start impactdrv >/dev/null
exec "$WINE_HOME/bin/wine" "C:\\users\\$USER\\AppData\\Local\\GameCenter\\GameCenter.exe"
