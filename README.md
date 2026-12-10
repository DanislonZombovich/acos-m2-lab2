# Лаба 2, модуль 2: распределение по частям

Здесь лежит готовый вариант второй лабораторной работы по 2-му модулю на C++17 (без сторонних зависимостей): потоковая обработка списка контактов `{Фамилия; Имя; Отчество; Номер телефона}` по шаблону **Producer -> Consumer** с ограниченной `BlockingQueue`, синхронизированной `ResultQueue`, хэш-таблицей по первой букве и записью результатов в отдельные файлы по буквам.

Ниже проект разбит на **3 полностью независимые части** для **Даниила Егорова**, **Егора Глазова** и **Максима Жулина**, чтобы каждый мог закоммитить свой уникальный набор файлов во второй (чистовой) репозиторий без пересечений и конфликтов слияния.

Для чистового репозитория файл [`SUBMISSION_README.md`](SUBMISSION_README.md) нужно положить туда под именем `README.md` (а сам `SUBMISSION_README.md` и этот файл инструкций не переносить).

## Сборка и запуск

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Быстрая проверка вручную:

```bash
./build/contacts_pipeline --generate contacts.txt --generate-count 10000 --input contacts.txt --output out --threads 4 --benchmark --query Д
./build/contacts_pipeline --input contacts.txt --output out --threads 3 --chunk-size 500 --queue-capacity 2 --delay-ms 30 --ordered --trace
```

## Распределение на 3 независимые части

Все 23 файла чистового репозитория разделены так, что ни один файл не повторяется у разных участников. Каждый берёт только свою часть, создаёт ветку и делает коммит (например, через Pull Request в `main`). Пересечений и конфликтов при merge не будет, так как `CMakeLists.txt` и документация целиком лежат в первой части.

`CMakeLists.txt` автоматически проверяет наличие файлов следующих частей через `EXISTS`, поэтому:
- после влития **Части 1** проект уже собирается и проходит `pipeline_tests` через `ctest`;
- после влития **Частей 1 + 2** собираются `lab2_core`, `lab2_domain` и проходят `pipeline_tests` + `contacts_tests`;
- после влития **Частей 1 + 2 + 3** собирается весь проект включая `contacts_pipeline` и все 3 набора тестов.

### Часть 1. Даниил Егоров: сборка, ядро Producer -> Consumer (`BlockingQueue`, `ResultQueue`, `Pipeline`), тесты ядра и `README.md`

Файлы (10 шт.):
- `.gitignore`
- `CMakeLists.txt`
- `README.md` (взять содержимое из `SUBMISSION_README.md`)
- `include/core/consumable_object.hpp`
- `include/core/blocking_queue.hpp`
- `include/core/result_queue.hpp`
- `include/core/trace_logger.hpp`
- `include/core/pipeline.hpp`
- `src/core/pipeline.cpp`
- `tests/test_pipeline.cpp`

Пример ветки и коммита:
- ветка: `feat/core-pipeline`
- коммит: `feat(core): add CMake setup, BlockingQueue, ResultQueue, Pipeline and core tests`

### Часть 2. Егор Глазов: UTF-8, парсер контактов, хэш-таблица по первой букве, `ContactChunkTask` и тесты домена

Файлы (9 шт.):
- `include/domain/utf8_utils.hpp`
- `src/domain/utf8_utils.cpp`
- `include/domain/contact.hpp`
- `src/domain/contact.cpp`
- `include/domain/contact_index.hpp`
- `src/domain/contact_index.cpp`
- `include/domain/contact_task.hpp`
- `src/domain/contact_task.cpp`
- `tests/test_contacts.cpp`

Пример ветки и коммита:
- ветка: `feat/domain-contacts-index`
- коммит: `feat(domain): implement UTF-8 helpers, contact parser, hash index and task tests`

### Часть 3. Максим Жулин: потоковый файловый I/O, генератор датасетов, CLI и интеграционные тесты

Файлы (4 шт.):
- `include/io/stream_io.hpp`
- `src/io/stream_io.cpp`
- `src/main.cpp`
- `tests/test_integration.cpp`

Пример ветки и коммита:
- ветка: `feat/io-cli-integration`
- коммит: `feat(io): implement chunked reader, per-letter writer, CLI and integration tests`
