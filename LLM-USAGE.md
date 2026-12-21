# Журнал использования LLM

Использование LLM разрешено правилами курса. Ниже — сводка по трём заданиям;
подробные журналы с привязкой к файлам и коммитам лежат в
`task1/LLM-USAGE.md`, `task2/LLM-USAGE.md`, `task3/LLM-USAGE.md`.

Инструмент: OpenCode (агент), модель DeepSeek V4.1 Flash 1214 Free.

## Задание 1 — `jilog` (2026-12-19)

| Что запрашивалось | Что вошло в репозиторий |
|---|---|
| Параметры варианта 8 (A–E) и ручная обработка КД-1/КД-2 | `task1/README.md`, `task1/tests/test_control.cpp` |
| Модель узла: RAII, глубокие копия/перемещение/сравнение, таблица с O(1) поиском и порядком вставки | `task1/include/jilog/*.hpp`, `task1/src/node.cpp`, `task1/src/error.cpp`, `task1/tests/test_node.cpp` |
| UTF-8 курсор, лексер, рекурсивный разбор, числа A=2, суррогаты, B=0, C=2, E=96, диагностика §4.8 | `task1/src/reader.cpp`, `task1/tests/test_reader.cpp` |
| Каноническая запись, эскейпинг D=1, экспоненциальные числа A=2 | `task1/src/writer.cpp`, `task1/tests/test_writer.cpp` |
| Golden-набор, эталонные таблицы, мини-фаззер на 10 000 мутаций | `task1/tests/test_golden.cpp`, `test_reference.cpp`, `test_fuzz.cpp` |
| CMake, санитайзеры, doctest 2.4.11, `.clang-format`, `.gitignore`, README и журнал LLM | `task1/CMakeLists.txt`, `task1/third_party/`, `task1/README.md`, `task1/LLM-USAGE.md` |

Проверка: 52 тест-кейса, 1254 проверки; Debug, Release и ASan/UBSan — чисто.

## Задание 2 — `lablog` (2026-12-20)

| Что запрашивалось | Что вошло в репозиторий |
|---|---|
| Сверка арифметики варианта 8 (K/S/M/F/T/C/R) по §5 | таблица «Мой вариант» в `task2/README.md` |
| Независимый расчёт КП-1 и КП-2 (CRC32, паддинг R=3) | дампы КП-1/КП-2 в `task2/README.md`, тесты `control_seq_1/2` |
| Каркас CMake, вендоринг doctest v2.4.11 | `task2/CMakeLists.txt`, `task2/third_party/doctest/` |
| CRC32, формат R=3, журнал и восстановление обрыва хвоста | `task2/src/crc32.cpp`, `task2/src/format.cpp`, `task2/src/journal.cpp`, `task2/src/posix.cpp` |
| Слой памяти, сводка, уплотнение, CLOCK и итератор | `task2/src/logger.cpp`, `task2/include/lablog/logger.hpp` |
| Набор тестов §6.1–§6.3 (включая oracle и инъекцию отказа) | `task2/tests/` |

Проверка: 41 тест-кейс, 58 010 проверок; Debug, Release и ASan/UBSan — чисто.

## Задание 3 — `wavebench` (2026-12-20)

| Что запрашивалось | Что вошло в репозиторий |
|---|---|
| Разбор спеки, план структуры и соответствие варианту 8 | структура `task3/include/wavebench/wavebench.hpp`, `task3/src/*.cpp`, `task3/tests/*` |
| API, валидация конфига, разностная схема по §2 | `task3/src/config.cpp` (CFL/размеры), `task3/src/numeric.cpp` (схема и три края), `task3/tests/oracle.cpp` |
| Многопоточный цикл: области, барьер, останов, обработка NaN, снимки | `task3/src/bench.cpp`, `task3/src/frame.cpp`, `task3/src/detail.hpp` |
| Набор doctest-тестов по §5.1 и §4.2 | `task3/tests/test_*.cpp` (28 тест-кейсов) |
| README, LLM-USAGE, CMake-опции санитайзеров, скрипт проверки | `task3/README.md`, `task3/LLM-USAGE.md`, `task3/CMakeLists.txt`, `task3/scripts/check_sanitizers.sh` |
| Команды сборки и диагностика прогонов ASan/UBSan и TSAN | результаты в `task3/README.md`; `-ffp-contract=off` в CMake для побитового совпадения |

Контрольный прогон КП §4.1 вычислен по формуле §2 и зафиксирован в
`task3/README.md` до реализации; с тестом совпал. Проверка: 28 тест-кейсов,
2217 проверок; Debug, Release, ASan/UBSan и TSAN — чисто.

## Ответственность

Все решения согласованы с постановками задач и проверены сборкой и тестами;
автор понимает каждый фрагмент кода и готов объяснить его на защите.
