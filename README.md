# Домашние задания по C++ (вариант v = 8)

Репозиторий с тремя домашними заданиями курса. Каждое задание лежит в своей
папке и приходит отдельным pull request'ом из ветки `taskN` в `main`.

| Папка | Ветка / PR | Проект | Краткое описание |
|---|---|---|---|
| [`task1/`](task1/README.md) | `task1` | **jilog** | Чтение, программная работа и каноническая запись журналов формата ЖИ-1 |
| [`task2/`](task2/README.md) | `task2` | **lablog** | Регистратор измерений с энергонезависимым журналом (POSIX I/O, CRC32, восстановление) |
| [`task3/`](task3/README.md) | `task3` | **wavebench** | Параллельный вычислительный стенд колебаний мембраны (многопоточность, снимки кадров) |

Во всех заданиях вариант `v = 8`; параметры варианта, контрольные примеры,
побайтовые форматы и принятые решения описаны в `README.md` соответствующей
папки. Журнал использования LLM — в корневом [`LLM-USAGE.md`](LLM-USAGE.md) и
в `taskN/LLM-USAGE.md` каждого задания.

## Сборка и тесты

Каждое задание — самостоятельный CMake-проект (C++20, CMake >= 3.16, doctest
2.4.11 вендорен в `third_party/`, интернет не нужен).

```bash
# task1 (jilog)
cmake -S task1 -B task1/build -DCMAKE_BUILD_TYPE=Debug
cmake --build task1/build -j
ctest --test-dir task1/build --output-on-failure

# task2 (lablog)
cmake -S task2 -B task2/build
cmake --build task2/build -j
ctest --test-dir task2/build --output-on-failure

# task3 (wavebench)
cmake -S task3 -B task3/build -DCMAKE_BUILD_TYPE=Release
cmake --build task3/build -j
ctest --test-dir task3/build --output-on-failure
```

Сборки с санитайзерами (`-DENABLE_SANITIZERS=ON`, для task3 также
`-DENABLE_TSAN=ON`) описаны в README каждого задания. Папки сборки (`build*`)
в репозиторий не входят.

## CI

GitHub Actions (`.github/workflows/ci.yml`) на каждый push и pull request
собирает и прогоняет тесты всех присутствующих в ветке заданий в двух
конфигурациях: `Release` и `Debug` + ASan/UBSan.

## Структура

```
task1/  jilog      include/ src/ tests/ third_party/ CMakeLists.txt README.md LLM-USAGE.md
task2/  lablog     include/ src/ tests/ third_party/ CMakeLists.txt README.md LLM-USAGE.md
task3/  wavebench  include/ src/ tests/ scripts/ third_party/ CMakeLists.txt README.md LLM-USAGE.md
```
