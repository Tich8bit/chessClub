# chessClub — система шахматного клуба

Учёт игроков, турниры, матчи, рейтинги Эло и аналитика. Одно ядро и две сборки: консольная и графическая на Qt 6 Widgets.

[![Quality Gate Status](https://sonarcloud.io/api/project_badges/measure?project=Tich8bit_chessClub&metric=alert_status)](https://sonarcloud.io/summary/new_code?id=Tich8bit_chessClub)

## Быстрый старт

Сборка GUI (PowerShell, из корня проекта):

```powershell
C:\Qt\Tools\CMake_64\bin\cmake.exe --build .\build --config Release --parallel
```

Запуск:

```powershell
.\build\Release\chessClubGui.exe
```

Если каталога `build` ещё нет, сначала выполните конфигурацию из раздела «GUI на Qt 6».

## Структура

```text
chessClub/
├─ CMakeLists.txt
├─ include/
│  ├─ common/
│  ├─ exceptions/
│  ├─ models/
│  ├─ services/
│  └─ gui/
│     ├─ app/
│     ├─ dialogs/
│     ├─ helpers/
│     ├─ pages/
│     └─ widgets/
├─ src/
│  ├─ common/
│  ├─ models/
│  ├─ services/
│  └─ gui/
│     ├─ app/
│     ├─ dialogs/
│     ├─ helpers/
│     ├─ pages/
│     └─ widgets/
├─ protocols/              протоколы проведённых партий
├─ build/                  каталог сборки (в .gitignore)
├─ club.txt                состояние клуба (машиночитаемое)
├─ journal.log             журнал действий
├─ report.txt              отчёт для человека
└─ README.md
```

Основные диалоговые модули GUI:

* `include/gui/dialogs/gameDialog.h` и `src/gui/dialogs/gameDialog.cpp` — интерактивная шахматная доска, розыгрыш и просмотр партий (`gameDialogHelpers`, `gameDialogReplay`);
* `include/gui/dialogs/addTournamentDialog.h` и `src/gui/dialogs/addTournamentDialog.cpp` — диалог создания турнира под выбранную систему проведения;
* `src/gui/pages/mainWindowUiHelpers.cpp` — вспомогательная отрисовка и оформление табличных представлений.

## Сборка одной командой

Конфигурация + сборка (PowerShell, из корня проекта, C++20 / MSVC / Qt 6):

```powershell
C:\Qt\Tools\CMake_64\bin\cmake.exe -S . -B .\build
C:\Qt\Tools\CMake_64\bin\cmake.exe --build .\build --config Release --parallel
```

Первая команда нужна один раз (или после изменения `CMakeLists.txt`), вторая — при каждой правке кода.

## Файлы данных

| Файл / каталог | Назначение |
| --- | --- |
| `club.txt` | состояние клуба: участники, турниры, партии, связи. Формат версионирован (`CHESSDB2`), старые файлы читаются |
| `journal.log` | журнал действий: добавления, удаления, записи на турниры, результаты, сохранения |
| `report.txt` | отчёт для человека: участники с рейтингами и очками, турниры, партии, турнирные таблицы |
| `protocols/` | текстовые протоколы отдельных партий с результатами и списком ходов |

## Рейтинг Эло

Результат партии пересчитывает рейтинг обоих игроков в дисциплине турнира:

| Контроль | K |
| --- | --- |
| Классика | 20 |
| Рапид | 30 |
| Блиц | 40 |

Партия вне турнира считается классической. Повторно записать результат нельзя — защита от двойного начисления. Вместе с рейтингом обновляются счётчики побед/ничьих/поражений.

## GUI на Qt 6

Требуется Qt 6 (компонент `Widgets`), C++20 и CMake 3.16+.

Полная последовательность с нуля:

```powershell
C:\Qt\Tools\CMake_64\bin\cmake.exe -S . -B .\build
C:\Qt\Tools\CMake_64\bin\cmake.exe --build .\build --config Release --parallel
.\build\Release\chessClubGui.exe
```

Возможности интерфейса:

* вкладки «Игроки», «Турниры», «Матчи», «Календарь», «Отчёт» и «Логи»;
* сортировка кликом по заголовку столбца и фильтр по таблице;
* добавление, редактирование, архивация и удаление участников, турниров и партий;
* запись игрока на турнир и снятие с него, жеребьёвка и турнирная сетка;
* интерактивная шахматная доска и ввод результата партии с пересчётом Эло;
* контроль пересечений по времени в расписании и выгрузка протоколов партий.

`club.txt`, `journal.log` и `report.txt` ищутся в текущем каталоге и родительских каталогах, поэтому GUI корректно работает при запуске из каталога сборки.

## Качество кода и статический анализ

* Исходники в UTF-8 без BOM.
* В проекте используется CMake с `AUTOMOC`, `AUTORCC` и `AUTOUIC` (`chessClubGui`).
* Проверка качества кода и статический анализ выполняются в **SonarCloud**: [Tich8bit / chessClub](https://sonarcloud.io/summary/new_code?id=Tich8bit_chessClub).