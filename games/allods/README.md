# Allods Online (VK Play) on top of the patched Wine

Prerequisite: a patched Wine runner in `~/Games/wine-impact` (see the top-level README).

```bash
games/allods/setup-prefix.sh   # prefix ~/Games/allods-prefix, DXVK, GameCenter installer
# install GameCenter and the game with the command that the script prints
games/allods/start.sh          # GameCenter -> Allods Online -> Play
games/allods/setup-prefix.sh   # once more after the first login to the world (MSAA off)
```

In GameCenter enable "Use DirectX 11"; in the game use the "Borderless window" display mode.
Variables: `WINE_HOME` (default `~/Games/wine-impact`), `WINEPREFIX` (default `~/Games/allods-prefix`).

Logs (inside the prefix, `drive_c/users/<user>/AppData/Local/`):
- `Temp/impactdiag.log` - anti-cheat diagnostics. A line `... 150029 <code>` = the driver failed to start;
  `100 ... 220601 c0000002` = `NtPowerInformation(PlatformRole)` was refused (the ntdll patch is missing or not applied).
- `GameCenter/main.log` (cp1251) - game launch.
- `C:\VK Play\Аллоды Онлайн\Personal\CrashReports\` - game crash reports.
