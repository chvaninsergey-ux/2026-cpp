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

// Base state: labels 1..3 with value "base" (record size 32 bytes each),
// journal size = 16 + 3 * 32 = 112 bytes.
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
    cfg.fault.max_bytes = 16;  // half of the 32-byte record (4 + 17 + 4 + 7 pad)
    logger log(dir.path(), cfg);

    CHECK_THROWS_AS(log.record(4, "tail"), io_error);
    // Failed mutation is not applied in memory (C1).
    CHECK(log.size() == 3);
    CHECK(log.read(4) == std::nullopt);
  }

  // The torn tail is trimmed on recovery; the confirmed base is intact.
  logger reopened(dir.path(), testutil::default_config());
  REQUIRE(reopened.size() == 3);
  check_base_entries(reopened);
  CHECK(reopened.read(4) == std::nullopt);
  CHECK(testutil::collect(reopened) == kBase);
  CHECK(reopened.journal_size() == base_size);

  // The logger is usable again after recovery.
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

  // The complete unsynced record may or may not survive a crash; the
  // recovered state must be a consistent prefix (C3): either the base state
  // or the base state plus the complete record, never anything else.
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
    // Even though the fsync completed, the exception means the mutation was
    // not applied to memory.
    CHECK(log.size() == 3);
    CHECK(log.read(4) == std::nullopt);
  }

  // The record was fsynced before the failure, so it must be recovered.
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
