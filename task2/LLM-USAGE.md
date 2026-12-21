# Журнал использования LLM — задание 2 (`lablog`), вариант 8

| Дата | Инструмент | Запрос | Что вошло в код |
|---|---|---|---|
| 2026-12-20 | DeepSeek V4.1 Flash (OpenCode) | Сверка арифметики варианта 8 (K/S/M/F/T/C/R) по §5 спеки | Таблица «Мой вариант» в README |
| 2026-12-20 | DeepSeek V4.1 Flash (OpenCode) | Независимый расчёт КП-1 и КП-2 (CRC32, паддинг R=3) | Дампы КП-1/КП-2 в README; тесты `control_seq_1`, `control_seq_2` |
| 2026-12-20 | DeepSeek V4.1 Flash (OpenCode) | Каркас CMake, вендоринг doctest v2.4.11 | `CMakeLists.txt`, `third_party/doctest/` |
| 2026-12-20 | DeepSeek V4.1 Flash (OpenCode) | Реализация CRC32, формата R=3, журнала и восстановления | `src/crc32.cpp`, `src/format.cpp`, `src/journal.cpp` |
| 2026-12-20 | DeepSeek V4.1 Flash (OpenCode) | Реализация слоя памяти, сводки, уплотнения, CLOCK и итератора | `src/logger.cpp`, `include/lablog/logger.hpp` |
| 2026-12-20 | DeepSeek V4.1 Flash (OpenCode) | Набор тестов §6.1–§6.3 | `tests/` |

Все решения согласованы с постановкой и проверены сборкой под ASan/UBSan;
ответственность за понимание каждого фрагмента — на авторе работы.
