#include <cstdint>
#include <filesystem>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "test_helpers.hpp"

using lablog::corrupt_error;
using lablog::logger;
namespace fs = std::filesystem;

namespace {

// Записывает `count` записей с метками 1..count и значениями "v1".."vN"
// (длина значения 2 для однозначного N, размер каждой записи 24 байта).
void write_baseline(const fs::path& dir, int count) {
  logger log(dir, testutil::default_config());
  for (int i = 1; i <= count; ++i) {
    CHECK(log.record(static_cast<std::uint64_t>(i), "v" + std::to_string(i)) == std::nullopt);
  }
}

void check_labels(const logger& log, const std::vector<std::uint64_t>& expected) {
  REQUIRE(log.size() == expected.size());
  std::vector<std::uint64_t> actual;
  for (const auto& entry : log) {
    actual.push_back(entry.first);
  }
  CHECK(actual == expected);
}

}  // namespace

TEST_CASE("empty journal file opens empty") {
  testutil::temp_dir dir("empty_journal");
  testutil::write_bytes(dir.path() / "journal.bin", {});

  {
    logger log(dir.path(), testutil::default_config());
    CHECK(log.size() == 0);
    CHECK(log.journal_size() == 16);
  }
  const auto bytes = testutil::read_bytes(dir.path() / "journal.bin");
  REQUIRE(bytes.size() == 16);
  CHECK(bytes[0] == 'L');
  CHECK(bytes[1] == 'A');
  CHECK(bytes[2] == 'B');
  CHECK(bytes[3] == 'L');
  CHECK(bytes[4] == 1);
  CHECK(bytes[5] == 0);
  CHECK(bytes[6] == 0);
  CHECK(bytes[7] == 0);

  logger reopened(dir.path(), testutil::default_config());
  CHECK(reopened.size() == 0);
}

TEST_CASE("torn tail one byte") {
  testutil::temp_dir dir("torn_one_byte");
  write_baseline(dir.path(), 3);
  const fs::path journal_path = dir.path() / "journal.bin";
  REQUIRE(fs::file_size(journal_path) == 16 + 3 * 24);

  fs::resize_file(journal_path, fs::file_size(journal_path) - 1);

  logger log(dir.path(), testutil::default_config());
  check_labels(log, {1, 2});
  CHECK(log.journal_size() == 16 + 2 * 24);
  CHECK(log.record(4, "v4") == std::nullopt);

  logger reopened(dir.path(), testutil::default_config());
  check_labels(reopened, {1, 2, 4});
}

TEST_CASE("torn tail half of last record") {
  testutil::temp_dir dir("torn_half_record");
  write_baseline(dir.path(), 3);  // каждая запись — 24 байта
  const fs::path journal_path = dir.path() / "journal.bin";
  const std::size_t size = static_cast<std::size_t>(fs::file_size(journal_path));
  REQUIRE(size == 16 + 3 * 24);

  fs::resize_file(journal_path, size - 12);  // половина последней записи

  logger log(dir.path(), testutil::default_config());
  check_labels(log, {1, 2});
  CHECK(log.journal_size() == 16 + 2 * 24);
}

TEST_CASE("torn tail whole last record plus one byte") {
  testutil::temp_dir dir("torn_record_plus_one");
  write_baseline(dir.path(), 3);
  const fs::path journal_path = dir.path() / "journal.bin";
  const std::size_t size = static_cast<std::size_t>(fs::file_size(journal_path));
  REQUIRE(size == 16 + 3 * 24);

  fs::resize_file(journal_path, size - (24 + 1));  // последняя запись + 1 байт предыдущей

  logger log(dir.path(), testutil::default_config());
  check_labels(log, {1});
  CHECK(log.journal_size() == 16 + 24);
}

TEST_CASE("corrupt payload drops damaged record and all after") {
  testutil::temp_dir dir("corrupt_payload");
  write_baseline(dir.path(), 3);  // записи со смещений 16, 40, 64 (по 24 байта)
  const fs::path journal_path = dir.path() / "journal.bin";
  auto bytes = testutil::read_bytes(journal_path);
  REQUIRE(bytes.size() == 16 + 3 * 24);

  // Вторая запись: заголовок 4 байта (смещения 40..43), payload начинается с 44.
  // Payload: опкод (44), метка (45..52), длина значения (53..56), значение "v2" (57..58).
  bytes[57] ^= 0xFF;
  testutil::write_bytes(journal_path, bytes);

  logger log(dir.path(), testutil::default_config());
  check_labels(log, {1});
  CHECK(log.journal_size() == 16 + 24);  // обрезано до валидного префикса
  CHECK(log.read(2) == std::nullopt);
  CHECK(log.read(3) == std::nullopt);
  REQUIRE(log.read(1).has_value());
  CHECK(*log.read(1) == "v1");
}

TEST_CASE("random garbage 100 seeds never crashes") {
  testutil::temp_dir root("garbage_100");
  for (unsigned seed = 0; seed < 100; ++seed) {
    for (int variant = 0; variant < 2; ++variant) {
      const fs::path dir =
          root.path() / ("s" + std::to_string(seed) + "_" + std::to_string(variant));
      fs::create_directories(dir);
      std::mt19937 rng(seed * 2 + static_cast<unsigned>(variant) + 12345u);
      std::vector<std::uint8_t> data;
      if (variant == 1) {
        data = {0x4C, 0x41, 0x42, 0x4C, 0x01, 0x00, 0x00, 0x00,
                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
      }
      for (int i = 0; i < 100; ++i) {
        data.push_back(static_cast<std::uint8_t>(rng() & 0xFFu));
      }
      testutil::write_bytes(dir / "journal.bin", data);
      try {
        logger log(dir, testutil::default_config());
        // Если случайные данные всё же приняты, регистратор должен работать корректно.
        (void)log.read(1);
        (void)testutil::collect(log);
        log.record(1, "ok");
        const auto value = log.read(1);
        CHECK(value.has_value());
        if (value.has_value()) {
          CHECK(*value == "ok");
        }
        CHECK(log.journal_size() >= 16);
      } catch (const corrupt_error&) {
        // Допустимый исход для мусорных данных.
      } catch (const std::exception& e) {
        CHECK_MESSAGE(false, "unexpected exception: " << e.what());
      }
    }
  }
}

TEST_CASE("summary of 100 labels truncates journal") {
  testutil::temp_dir dir("summary_100");
  {
    logger log(dir.path(), testutil::default_config());
    for (std::uint64_t i = 0; i < 100; ++i) {
      CHECK(log.record(i, "value-" + std::to_string(i)) == std::nullopt);
    }
    CHECK(log.journal_size() > 16);
    log.summary();
    CHECK(log.journal_size() == 16);
    CHECK(fs::exists(dir.path() / "summary.bin"));
    CHECK(!fs::exists(dir.path() / "summary.bin.tmp"));
    CHECK(!fs::exists(dir.path() / "journal.bin.tmp"));
    const auto summary = testutil::read_bytes(dir.path() / "summary.bin");
    REQUIRE(summary.size() > 16);
    CHECK(summary[0] == 'L');
    CHECK(summary[1] == 'A');
    CHECK(summary[2] == 'B');
    CHECK(summary[3] == 'L');
    CHECK(summary[4] == 1);
    // Теперь журнал — это только заголовок.
    CHECK(testutil::read_bytes(dir.path() / "journal.bin").size() == 16);
  }

  logger reopened(dir.path(), testutil::default_config());
  REQUIRE(reopened.size() == 100);
  for (std::uint64_t i = 0; i < 100; ++i) {
    const auto v = reopened.read(i);
    REQUIRE(v.has_value());
    CHECK(*v == "value-" + std::to_string(i));
  }
  std::vector<std::uint64_t> labels;
  for (const auto& entry : reopened) {
    labels.push_back(entry.first);
  }
  std::vector<std::uint64_t> expected(100);
  for (std::uint64_t i = 0; i < 100; ++i) {
    expected[i] = i;
  }
  CHECK(labels == expected);
}

TEST_CASE("summary layering with journal") {
  testutil::temp_dir dir("summary_layering");
  {
    logger log(dir.path(), testutil::default_config());
    for (std::uint64_t i = 1; i <= 10; ++i) {
      CHECK(log.record(i, "old_" + std::to_string(i)) == std::nullopt);
    }
    log.summary();
    CHECK(log.journal_size() == 16);
    CHECK(log.record(1, "new1").has_value());  // перезапись записи, которая находится в сводке
    CHECK(log.erase(2).has_value());           // tombstone для метки, которая есть только в сводке
    CHECK(log.record(11, "new11") == std::nullopt);
  }

  {
    logger log(dir.path(), testutil::default_config());
    REQUIRE(log.size() == 10);
    const auto v1 = log.read(1);
    REQUIRE(v1.has_value());
    CHECK(*v1 == "new1");
    CHECK(log.read(2) == std::nullopt);
    const auto v3 = log.read(3);
    REQUIRE(v3.has_value());
    CHECK(*v3 == "old_3");
    const auto v11 = log.read(11);
    REQUIRE(v11.has_value());
    CHECK(*v11 == "new11");
    check_labels(log, {1, 3, 4, 5, 6, 7, 8, 9, 10, 11});

    // Уплотнение поверх старой сводки должно сохранить tombstone для метки 2.
    log.compact();
    CHECK(log.journal_size() > 16);
  }

  logger reopened(dir.path(), testutil::default_config());
  REQUIRE(reopened.size() == 10);
  CHECK(reopened.read(2) == std::nullopt);
  check_labels(reopened, {1, 3, 4, 5, 6, 7, 8, 9, 10, 11});
  const auto v1 = reopened.read(1);
  REQUIRE(v1.has_value());
  CHECK(*v1 == "new1");
}

TEST_CASE("compaction keeps tombstone over old summary") {
  testutil::temp_dir dir("compact_tombstone_summary");
  {
    logger log(dir.path(), testutil::default_config());
    for (std::uint64_t i = 1; i <= 5; ++i) {
      CHECK(log.record(i, "val" + std::to_string(i)) == std::nullopt);
    }
    log.summary();
    CHECK(log.erase(2).has_value());
    CHECK(log.erase(4).has_value());
    log.compact();
    // Старая сводка всё ещё перечисляет метки 1..5, поэтому в журнале должны быть tombstone'ы 2
    // и 4.
    const auto bytes = testutil::read_bytes(dir.path() / "journal.bin");
    REQUIRE(bytes.size() > 16);
    // Как минимум живые записи (1,3,5) и два tombstone'а.
    CHECK(log.journal_size() > 16 + 3 * 24);
  }
  {
    logger log(dir.path(), testutil::default_config());
    check_labels(log, {1, 3, 5});
    CHECK(log.read(2) == std::nullopt);
    CHECK(log.read(4) == std::nullopt);
    // Новая сводка забывает tombstone'ы; журнал становится просто заголовком.
    log.summary();
    CHECK(log.journal_size() == 16);
  }
  logger reopened(dir.path(), testutil::default_config());
  check_labels(reopened, {1, 3, 5});
  CHECK(reopened.read(2) == std::nullopt);
  CHECK(reopened.read(4) == std::nullopt);
}

TEST_CASE("policy T explicit compact only") {
  testutil::temp_dir dir("policy_t_explicit");
  {
    logger log(dir.path(), testutil::default_config());
    for (std::uint64_t i = 0; i < 200; ++i) {
      CHECK(log.record(i, "x") == std::nullopt);
    }
    // Каждое значение "x": payload 14 байт, запись 24 байта.
    CHECK(log.journal_size() == 16 + 200 * 24);

    for (std::uint64_t i = 0; i < 100; ++i) {
      CHECK(log.record(i, "y").has_value());
    }
    // T = 2: автоматического уплотнения не было.
    CHECK(log.journal_size() == 16 + 300 * 24);
  }
  {
    logger log(dir.path(), testutil::default_config());
    REQUIRE(log.size() == 200);
    log.compact();  // явное уплотнение
    CHECK(log.journal_size() == 16 + 200 * 24);
  }
  logger reopened(dir.path(), testutil::default_config());
  REQUIRE(reopened.size() == 200);
  for (std::uint64_t i = 0; i < 200; ++i) {
    const auto v = reopened.read(i);
    REQUIRE(v.has_value());
    CHECK(*v == (i < 100 ? "y" : "x"));
  }
}

TEST_CASE("compaction drops overwritten and erased records") {
  testutil::temp_dir dir("compact_dead");
  {
    logger log(dir.path(), testutil::default_config());
    CHECK(log.record(1, "a") == std::nullopt);
    CHECK(log.record(1, "b").has_value());
    CHECK(log.record(2, "c") == std::nullopt);
    CHECK(log.erase(1).has_value());
    // Сводки нет: после уплотнения остаётся только живая метка 2.
    log.compact();
    CHECK(log.journal_size() == 16 + 24);
  }
  logger reopened(dir.path(), testutil::default_config());
  check_labels(reopened, {2});
  const auto v = reopened.read(2);
  REQUIRE(v.has_value());
  CHECK(*v == "c");
  CHECK(reopened.read(1) == std::nullopt);
}

TEST_CASE("fsync policy group of four") {
  testutil::temp_dir dir("fsync_policy");
  logger log(dir.path(), testutil::default_config());
  CHECK(log.sync_count() == 0);

  for (std::uint64_t i = 1; i <= 3; ++i) {
    CHECK(log.record(i, "v") == std::nullopt);
    CHECK(log.sync_count() == 0);
  }
  CHECK(log.record(4, "v") == std::nullopt);
  CHECK(log.sync_count() == 1);  // групповой fsync после 4-й мутации

  for (std::uint64_t i = 5; i <= 7; ++i) {
    CHECK(log.record(i, "v") == std::nullopt);
    CHECK(log.sync_count() == 1);
  }
  CHECK(log.record(8, "v") == std::nullopt);
  CHECK(log.sync_count() == 2);

  // erase() — тоже мутация и участвует в групповом счётчике.
  for (std::uint64_t i = 1; i <= 3; ++i) {
    CHECK(log.erase(i).has_value());
    CHECK(log.sync_count() == 2);
  }
  CHECK(log.erase(4).has_value());
  CHECK(log.sync_count() == 3);
}

TEST_CASE("fsync forced at summary compact and destructor") {
  testutil::temp_dir dir("fsync_forced");
  {
    logger log(dir.path(), testutil::default_config());
    CHECK(log.record(1, "a") == std::nullopt);  // несинхронизированных операций = 1 < 4
    CHECK(log.sync_count() == 0);
    log.summary();  // должен выполнить fsync/обрезку журнала даже ниже порога группы
    CHECK(log.journal_size() == 16);
    // Ещё одна операция и уплотнение ниже порога группы.
    CHECK(log.record(2, "b") == std::nullopt);
    log.compact();
    CHECK(log.journal_size() == 16 + 2 * 24);
  }
  // Деструктор сбрасывает оставшуюся несинхронизированную мутацию; данные переживают переоткрытие.
  logger reopened(dir.path(), testutil::default_config());
  REQUIRE(reopened.size() == 2);
  const auto v1 = reopened.read(1);
  REQUIRE(v1.has_value());
  CHECK(*v1 == "a");
  const auto v2 = reopened.read(2);
  REQUIRE(v2.has_value());
  CHECK(*v2 == "b");
}
