# Журнал использования LLM

- **Дата:** 2026-12-19
- **Инструмент:** OpenCode (агент), модель DeepSeek V4.1 Flash 1214 Free
- **Исходный запрос:** прочитать `~/Downloads/README.md` и
  `~/Downloads/task1-jilog.md`, выполнить задание 1 (`jilog`) для варианта 8
  строго по правилам курса, собрать и проверить в Linux-среде.

## Что запрашивалось и что вошло в результат

| Дата | Запрос к LLM | Вошло в репозиторий |
|---|---|---|
| 2026-12-19 | Определить параметры варианта 8 (A–E) и вручную обработать КД-1/КД-2 по §5.1 | `README.md` (раздел «Мой вариант»), `tests/test_control.cpp` |
| 2026-12-19 | Спроектировать владеющий узел (RAII, глубокие копия/перемещение/сравнение, таблица с O(1) поиском и порядком вставки) | `include/jilog/error.hpp`, `include/jilog/node.hpp`, `src/error.cpp`, `src/node.cpp`, `tests/test_node.cpp` |
| 2026-12-19 | Реализовать UTF-8 курсор с кодовыми позициями, лексер, рекурсивный спуск, числа A=2, суррогаты, B=0, C=2, E=96, диагностику §4.8 | `include/jilog/reader.hpp`, `src/reader.cpp`, `tests/test_reader.cpp` |
| 2026-12-19 | Реализовать каноническую запись: компактный/отступный режимы, эскейпинг D=1, экспоненциальные числа A=2 | `include/jilog/writer.hpp`, `src/writer.cpp`, `tests/test_writer.cpp` |
| 2026-12-19 | Составить golden-набор и собственные эталонные таблицы (байты вывода и координаты ошибок), мини-фаззер на 10 000 мутаций | `tests/test_golden.cpp`, `tests/test_reference.cpp`, `tests/test_fuzz.cpp` |
| 2026-12-19 | Настроить CMake (Debug/Release, `ENABLE_SANITIZERS`, `unit_tests`/ctest), подключить офлайн doctest 2.4.11, оформить `.clang-format`, `.gitignore` | `CMakeLists.txt`, `.clang-format`, `.gitignore`, `third_party/doctest/` |
| 2026-12-19 | Сформировать README и журнал LLM | `README.md`, `LLM-USAGE.md` |

## Проверка агентом

- `cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug && cmake --build build`
- `./build/unit_tests` — 52 тест-кейса, 1254 проверки, все прошли.
- Debug + `-DENABLE_SANITIZERS=ON` (ASan/UBSan): все тесты прошли, замечаний
  санитайзеров нет (включая фаззер).
- Release: сборка и тесты проверены.
- Исходные файлы в `~/Downloads` не изменялись.
