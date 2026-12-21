# Домашние задания (вариант v = 8)

Репозиторий с тремя домашними заданиями курса C++20.

| Папка | Проект | Краткое описание |
|---|---|---|
| [`task1/`](task1/README.md) | **jilog** | Чтение, программная работа и каноническая запись журналов формата ЖИ-1 |
| [`task2/`](task2/README.md) | **lablog** | Регистратор измерений с энергонезависимым журналом (POSIX I/O, CRC32, восстановление) |
| [`task3/`](task3/README.md) | **wavebench** | Параллельный вычислительный стенд колебаний мембраны (многопоточность, снимки кадров) |

Во всех заданиях вариант `v = 8`; конкретные параметры варианта и контрольные
примеры описаны в `README.md` соответствующей папки.

## Сборка и тесты

Каждое задание — самостоятельный CMake-проект (C++20, CMake >= 3.16, doctest
вендорен в `third_party/`, интернет не нужен).

```bash
# task1
cmake -S task1 -B task1/build -DCMAKE_BUILD_TYPE=Debug
cmake --build task1/build -j
ctest --test-dir task1/build --output-on-failure

# task2
cmake -S task2 -B task2/build
cmake --build task2/build -j
ctest --test-dir task2/build --output-on-failure

# task3
cmake -S task3 -B task3/build -DCMAKE_BUILD_TYPE=Release
cmake --build task3/build -j
ctest --test-dir task3/build --output-on-failure
```

Сборки с санитайзерами (`-DENABLE_SANITIZERS=ON`, `-DENABLE_TSAN=ON`) описаны
в README каждого задания. Папки сборки (`build*`) в репозиторий не входят.

## Структура

```
task1/  jilog      include/ src/ tests/ third_party/ CMakeLists.txt README.md LLM-USAGE.md
task2/  lablog     include/ src/ tests/ third_party/ CMakeLists.txt README.md LLM-USAGE.md
task3/  wavebench  include/ src/ tests/ scripts/ third_party/ CMakeLists.txt README.md LLM-USAGE.md
```
