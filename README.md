# chessClub — система шахматного клуба

Учёт игроков и тренеров, турниры, тренировки, матчи, рейтинги и аналитика.
Одно ядро и две сборки: консольная и графическая на Qt 6 Widgets.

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
├─ build/                  каталог сборки (в .gitignore)
├─ club.txt                состояние клуба (машиночитаемое)
├─ journal.log             журнал действий
├─ report.txt              отчёт для человека
└─ README.md
```

Основные диалоговые модули GUI:
- `include/gui/dialogs/dialogUiHelpers.h` и `src/gui/dialogs/dialogUiHelpers.cpp` — общие хелперы виджетов, компоновки, стилей кнопок/чекбоксов и кросс-платформенный `toUnderlying`;
- `include/gui/dialogs/addTournamentDialog.h` и `src/gui/dialogs/addTournamentDialog.cpp` — диалог создания турнира (параметры сгруппированы в `TournamentValues` и `SystemOptionWidgets`);
- `src/gui/pages/mainWindowUiHelpers.cpp` — отрисовка иконок заголовков таблиц через композицию (`CenteredIconHeaderPainter`).

## Сборка одной командой

Конфигурация + сборка (PowerShell, из корня проекта, C++20 / MSVC / Qt 6):

```powershell
C:\Qt\Tools\CMake_64\bin\cmake.exe -S . -B .\build
C:\Qt\Tools\CMake_64\bin\cmake.exe --build .\build --config Release --parallel
```

Первая команда нужна один раз (или после изменения `CMakeLists.txt`), вторая — при каждой правке кода.

## Файлы данных

| Файл | Назначение |
|---|---|
| `club.txt` | состояние клуба: участники, события, партии, связи. Формат версионирован (`CHESSDB2`), старые файлы читаются |
| `journal.log` | журнал действий: добавления, удаления, записи на турниры, результаты, сохранения |
| `report.txt` | отчёт для человека: участники с рейтингами и очками, события, партии, турнирные таблицы |

## Рейтинг Эло

Результат партии пересчитывает рейтинг обоих игроков в дисциплине турнира:

| Контроль | K |
|---|---|
| Классика | 20 |
| Рапид | 30 |
| Блиц | 40 |

Партия вне турнира считается классической. Повторно записать результат нельзя —
защита от двойного начисления. Вместе с рейтингом обновляются счётчики побед/ничьих/поражений.

## GUI на Qt 6

Требуется Qt 6 (компонент `Widgets`), C++20 и CMake 3.16+.

Полная последовательность с нуля:

```powershell
C:\Qt\Tools\CMake_64\bin\cmake.exe -S . -B .\build
C:\Qt\Tools\CMake_64\bin\cmake.exe --build .\build --config Release --parallel
.\build\Release\chessClubGui.exe
```

Возможности интерфейса:

- вкладки «Игроки», «Тренеры», «Турниры», «Матчи» и календарь;
- сортировка кликом по заголовку столбца и фильтр по таблице;
- добавление и удаление участников, турниров, партий (удаление каскадное);
- запись игрока на турнир и снятие с него;
- ввод результата партии с пересчётом Эло;
- турнирная таблица и меню «Файл»: загрузить, сохранить, отчёт.

`club.txt`, `journal.log` и `report.txt` ищутся в текущем каталоге и родительских каталогах,
поэтому GUI корректно работает при запуске из каталога сборки.

## Качество кода и статический анализ

- Исходники в UTF-8 без BOM.
- В проекте используется CMake с `AUTOMOC`, `AUTORCC` и `AUTOUIC` (`chessClubGui`).
- При рефакторинге GUI общие элементы диалогов выносятся в `dialogUiHelpers`, а дублирование и замечания Sonar контролируются перед коммитом.
