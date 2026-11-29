# wine-impact-anticheat

Патчи и CI-сборка Wine для запуска Windows-игр с античитом **Impact / MRAC** (драйвер `impactdrv*.sys`) на Linux.
Патчи добавляют в Wine недостающие функции ядра Windows (`ntoskrnl.exe`) и один запрос в `ntdll`; саму игру и античит они не изменяют.

Проверено на игре с античитом Impact/MRAC — профиль игры лежит в репозитории.
Решение не привязано к одной игре: любые игры с античитом Impact/MRAC используют те же функции ядра Windows.

Основа: [Neoplayer/allods-macos](https://github.com/Neoplayer/allods-macos) (патчи для macOS/CrossOver, платформонезависимая часть перенесена на Linux).
Неофициальный проект, не связан с разработчиками игр, античита, VK Play и CodeWeavers. Используйте на свой риск и с учётом правил сервиса.

## Статус

| Wine | Набор патчей | Статус |
|---|---|---|
| **11.0** | `patches/11.0` (точные патчи) | проверено: полный Wine собирается, игра запускается |
| другие версии, форки (11.x, wine_lg, Proton) | `patches/adaptive` (автоматическая адаптация) | **экспериментально**: патчи применяются и собираются, запуск игры на новых версиях не подтверждён |

## Быстрый старт (GitHub Actions)

1. Форкните/загрузите репозиторий на GitHub.
2. **Actions → Build patched Wine → Run workflow**:

   | поле | значение |
   |---|---|
   | `source` | версия Wine (`11.0`, `11.19`), ссылка на tarball или `репозиторий@тег` |
   | `mode` | `wine` — весь Wine как готовый runner (40–90 мин); `ntoskrnl` — только `ntoskrnl.exe`; `check` — только проверить патчи |
   | `patches` | `auto` (по умолчанию: `11.0` для Wine 11.0, иначе `adaptive`), либо набор явно |

3. Скачайте artifact `wine-impact-<версия>` и распакуйте:

   ```bash
   scripts/install-wine.sh ~/Downloads/wine-impact-wine-11.0.tar.xz     # -> ~/Games/wine-impact (WINE_HOME)
   ```

   Runner можно распаковать и в каталог runner-ов Lutris/PortProton/Bottles — `bin/wine` самодостаточен.
4. Дальше — настройка профиля игры (см. ниже).

Каждый запуск сохраняет `report-<версия>`: таблицу применённых патчей (`patch-report.md`), diff, логи фаз сборки и `*.rej`.

## Локальная сборка

```bash
scripts/build-wine.sh 11.0              # скачать, наложить патчи, собрать, поставить в ~/Games/wine-impact
scripts/build-wine.sh 11.19 wine adaptive
scripts/build-wine.sh 11.0 ntoskrnl     # только ntoskrnl.exe -> ~/Games/src/out/ntoskrnl.exe
```

Зависимости (Debian/Ubuntu) — в шаге «Install build dependencies» файла `.github/workflows/build-wine.yml`.

## Только ntoskrnl.exe

```bash
scripts/deploy.sh ntoskrnl.exe /путь/к/runtime      # Wine, Proton, Proton-GE, PortProton; делает бэкап .bak.<дата>
```

`ntoskrnl.exe` нужно собирать из исходников **той же версии** Wine, в которую его ставите (протокол wineserver, ABI ntdll).
Подмодуль `wine` в proton-ge-custom — это Wine от Valve без патчей GE: режим `wine` на таком источнике даёт обычный Wine с патчем, а не Proton.

## Патчи

```
patches/11.0/        ntoskrnl-impactdrv.patch, ntdll-platform-role.patch — точные патчи под Wine 11.0
patches/adaptive/    series + core/*.patch (малые контекстные правки) + overlay/*.c (новый код, вставка по имени функции)
scripts/patchkit.py  движок применения для adaptive (+ selftest без Wine)
```

Что делают патчи:

- `ntoskrnl.exe`: MDL и память (`MmProbeAndLockPages`, `MmMapLockedPagesSpecifyCache`, …); разрешение handle из процесса клиента IRP;
  `KeGetCurrentThread` и `gs:[0x188]`; имперсонация (`SeCreateClientSecurity`, …); уведомления о процессах
  (`PsSetCreateProcessNotifyRoutine`); информация о процессах (`PsGetProcessImageFileName`, `MmCopyVirtualMemory`, …).
  Всё это нужно драйверу античита, который работает внутри `winedevice`.

- `ntdll`: `NtPowerInformation(PlatformRole)`. Без него античит отказывается стартовать (в логе `220601 c0000002`).
  Этот патч нужен для **любой** версии Wine — он входит и в набор `adaptive`.

Директивы `patches/adaptive/series` описаны в шапке `scripts/patchkit.py`. Тесты движка: `python3 scripts/patchkit.py selftest`.

## Новая версия Wine не собирается или игра не стартует

1. Запустите `mode=check` и откройте `patch-report.md`: `FAIL` указывает шаг.
2. `does not apply` — поправьте нужный `patches/adaptive/core/*.patch`.
3. `duplicate definitions` или ошибки компиляции — добавьте имя в `@force` нужного `overlay/*.c` либо уберите функцию, если новая версия Wine реализует её иначе.
4. Сборка прошла, но античит не стартует — смотрите диагностический лог игры и проверьте, что в патченом Wine есть маркер:
   `grep -aE 'IMPACT_OVERLAY_V1|wine_process_monitor' lib/wine/x86_64-windows/ntoskrnl.exe`.
5. Прикладывайте логи из `report-*` и `impact-ntoskrnl.diff`.

## Настройка игры (GameCenter)

Для игр, запускаемых через VK Play GameCenter:

- В GameCenter включите **"Use DirectX 11"**
- В игре выберите режим отображения **"Borderless window"**

Переменные окружения:
- `WINE_HOME` — путь к Wine runner (по умолчанию `~/Games/wine-impact`)
- `WINEPREFIX` — префикс Wine для игры (по умолчанию `~/Games/allods-prefix`)

Диагностические логи (внутри префикса, `drive_c/users/<user>/AppData/Local/`):
- `Temp/impactdiag.log` — диагностика античита. Строка `... 150029 <code>` = драйвер не запустился;
  `100 ... 220601 c0000002` = `NtPowerInformation(PlatformRole)` отклонён (патч ntdll не применён).
- `GameCenter/main.log` (cp1251) — запуск игры.
- `C:\VK Play\<Game>\Personal\CrashReports\` — отчёты о крашах.

## Лицензия

Скрипты и документация — MIT (`LICENSE`). Патчи в `patches/` — LGPL-2.1-or-later, как и Wine (автор исходных патчей — Neoplayer).
