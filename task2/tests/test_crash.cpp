#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "test_helpers.hpp"

using lablog::io_error;
using lablog::logger;
namespace fs = std::filesystem;

namespace {

// Базовое состояние: метки 1..3 со значением "base" (размер каждой записи 32 байта),
// размер журнала = 16 + 3 * 32 = 112 байт.
void write_base(const fs::path& dir) {
  logger log(dir, testutil::default_config());
  for (std::uint64_t i = 1; i <= 3; ++i) {
    CHECK(log.record(i, "base") == std::nullopt);
  }
  CHECK(log.journal_size() == 16 + 3 * 32);
}

void check_base_entries(const logger& log) {
  for (std::uint64_t i = 1; i <= 3; ++i) {
    const auto value = log.read(i);
    REQUIRE(value.has_value());
    CHECK(*value == "base");
  }
}

const std::vector<logger::value_type> kBase{{1, "base"}, {2, "base"}, {3, "base"}};

}  // namespace

TEST_CASE("crash partial record write") {
  testutil::temp_dir dir("crash_partial");
  write_base(dir.path());
  const std::size_t base_size = static_cast<std::size_t>(fs::file_size(dir.path() / "journal.bin"));
  REQUIRE(base_size == 112);

  {
    lablog::config cfg = testutil::default_config();
    cfg.fault.type = lablog::fault_action::kind::short_write;
    cfg.fault.max_bytes = 16;  // половина 32-байтовой записи (4 + 17 + 4 + 7 паддинга)
    logger log(dir.path(), cfg);

    CHECK_THROWS_AS(log.record(4, "tail"), io_error);
    // Неудачная мутация не применяется в памяти (C1).
    CHECK(log.size() == 3);
    CHECK(log.read(4) == std::nullopt);
  }

  // Оборванный хвост обрезается при восстановлении; подтверждённая база цела.
  logger reopened(dir.path(), testutil::default_config());
  REQUIRE(reopened.size() == 3);
  check_base_entries(reopened);
  CHECK(reopened.read(4) == std::nullopt);
  CHECK(testutil::collect(reopened) == kBase);
  CHECK(reopened.journal_size() == base_size);

  // После восстановления регистратор снова пригоден к работе.
  CHECK(reopened.record(4, "tail") == std::nullopt);
  logger again(dir.path(), testutil::default_config());
  REQUIRE(again.size() == 4);
  const auto v4 = again.read(4);
  REQUIRE(v4.has_value());
  CHECK(*v4 == "tail");
}

TEST_CASE("crash after write before fsync") {
  testutil::temp_dir dir("crash_before_fsync");
  write_base(dir.path());

  {
    lablog::config cfg = testutil::default_config();
    cfg.fault.type = lablog::fault_action::kind::before_fsync;
    logger log(dir.path(), cfg);

    CHECK_THROWS_AS(log.record(4, "tail"), io_error);
    CHECK(log.size() == 3);
    CHECK(log.read(4) == std::nullopt);
  }

  // Полная несинхронизированная запись может пережить крах, а может и нет;
  // восстановленное состояние должно быть согласованным префиксом (C3): либо
  // базовое состояние, либо базовое состояние плюс полная запись, и ничего другого.
  logger reopened(dir.path(), testutil::default_config());
  check_base_entries(reopened);
  CHECK((reopened.size() == 3 || reopened.size() == 4));
  if (reopened.size() == 3) {
    CHECK(reopened.read(4) == std::nullopt);
    CHECK(testutil::collect(reopened) == kBase);
    CHECK(reopened.journal_size() == 112);
  } else {
    const auto v4 = reopened.read(4);
    REQUIRE(v4.has_value());
    CHECK(*v4 == "tail");
    auto expected = kBase;
    expected.emplace_back(4, "tail");
    CHECK(testutil::collect(reopened) == expected);
    CHECK(reopened.journal_size() == 112 + 32);
  }
}

TEST_CASE("crash after record fsync") {
  testutil::temp_dir dir("crash_after_fsync");
  write_base(dir.path());

  {
    lablog::config cfg = testutil::default_config();
    cfg.fault.type = lablog::fault_action::kind::after_fsync;
    logger log(dir.path(), cfg);

    CHECK_THROWS_AS(log.record(4, "tail"), io_error);
    // Хотя fsync завершился, исключение означает, что мутация не была
    // применена к памяти.
    CHECK(log.size() == 3);
    CHECK(log.read(4) == std::nullopt);
  }

  // Запись была синхронизирована до отказа, поэтому она должна восстановиться.
  logger reopened(dir.path(), testutil::default_config());
  REQUIRE(reopened.size() == 4);
  check_base_entries(reopened);
  const auto v4 = reopened.read(4);
  REQUIRE(v4.has_value());
  CHECK(*v4 == "tail");
  auto expected = kBase;
  expected.emplace_back(4, "tail");
  CHECK(testutil::collect(reopened) == expected);
  CHECK(reopened.journal_size() == 112 + 32);
}
