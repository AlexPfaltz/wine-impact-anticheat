# wine-impact-anticheat

Патчи и CI-сборка Wine для запуска Windows-игр с античитом **Impact / MRAC** (драйвер `impactdrv*.sys`) на Linux.
Патчи добавляют в Wine недостающие функции ядра Windows (`ntoskrnl.exe`) и один запрос в `ntdll`; саму игру и античит они не изменяют.

Решение не привязано к одной игре: любые игры с античитом Impact/MRAC используют те же функции ядра Windows.

Основа: [Neoplayer/allods-macos](https://github.com/Neoplayer/allods-macos) (патчи для macOS/CrossOver, платформонезависимая часть перенесена на Linux).
Неофициальный проект, не связан с разработчиками игр, античита, VK Play и CodeWeavers. Используйте на свой риск и с учётом правил сервиса.

## Статус

| Wine | Набор патчей | Статус |
|---|---|---|
| **11.0** | `patches/11.0` (точные патчи) | проверено: полный Wine собирается, игра запускается |
| другие версии, форки (11.x, wine_lg, Proton) | `patches/adaptive` (автоматическая адаптация) | **экспериментально**: патчи применяются и собираются, запуск игры на новых версиях не подтверждён |

## Установка

### Готовый Wine (рекомендуется)

Скачайте готовый патченый Wine из [Releases](https://github.com/AlexPfaltz/wine-impact-anticheat/releases), распакуйте:

```bash
tar -xJf wine-impact-wine-11.0.tar.xz -C ~/Games/wine-impact
```

Runner самодостаточен — `bin/wine` работает из любой папки. Можно распаковать в Lutris/PortProton/Bottles.

Переменные окружения (опционально):
- `WINE_HOME` — путь к Wine runner (по умолчанию `~/Games/wine-impact`)
- `WINEPREFIX` — префикс Wine для игры (по умолчанию `~/Games/wine-impact`)

### Сборка из исходников

Для тех, кто хочет собрать сам:

1. **Форкните** репозиторий на GitHub.
2. **GitHub Actions → Build patched Wine → Run workflow**:

   | поле | значение |
   |---|---|
   | `source` | версия Wine (`11.0`, `11.19`), ссылка на tarball или `репозиторий@тег` |
   | `mode` | `wine` — весь Wine как готовый runner (40–90 мин); `ntoskrnl` — только `ntoskrnl.exe`; `check` — только проверить патчи |
   | `patches` | `auto` (по умолчанию: `11.0` для Wine 11.0, иначе `adaptive`), либо набор явно |

3. Скачайте artifact `wine-impact-<версия>` и распакуйте.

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

## Лицензия

Скрипты и документация — MIT (`LICENSE`). Патчи в `patches/` — LGPL-2.1-or-later, как и Wine (автор исходных патчей — Neoplayer).
