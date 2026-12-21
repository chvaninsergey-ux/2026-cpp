#include <cstdint>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "test_helpers.hpp"

using lablog::logger;

namespace {

std::string value_for(std::uint64_t label) {
  std::string value(20, static_cast<char>('a' + static_cast<int>(label % 26)));
  value += std::to_string(label);
  return value;
}

}  // namespace

TEST_CASE("eviction over ram limit keeps data on disk") {
  testutil::temp_dir dir("eviction_disk");
  lablog::config cfg = testutil::default_config();
  cfg.ram_limit = 100;  // holds at most one cached value (each >= 52 bytes)

  {
    logger log(dir.path(), cfg);
    for (std::uint64_t label = 0; label < 200; ++label) {
      CHECK(log.record(label, value_for(label)) == std::nullopt);
    }
    CHECK(log.size() == 200);
    CHECK(log.cached_count() <= 1);
    CHECK(log.journal_size() > 16);

    // Early labels have been evicted from RAM...
    CHECK(!log.is_cached(0));
    const std::size_t journal_before = log.journal_size();

    // ...but remain readable from disk with the correct value.
    for (std::uint64_t label = 0; label < 200; ++label) {
      const auto value = log.read(label);
      REQUIRE(value.has_value());
      CHECK(*value == value_for(label));
    }
    // Reads do not modify the journal; eviction never deletes data.
    CHECK(log.size() == 200);
    CHECK(log.journal_size() == journal_before);
    CHECK(log.cached_count() <= 1);
  }

  // Reopen: nothing was lost.
  logger reopened(dir.path(), cfg);
  REQUIRE(reopened.size() == 200);
  for (std::uint64_t label = 0; label < 200; ++label) {
    const auto value = reopened.read(label);
    REQUIRE(value.has_value());
    CHECK(*value == value_for(label));
  }
}

TEST_CASE("eviction clock order") {
  testutil::temp_dir dir("clock_order");
  lablog::config cfg = testutil::default_config();
  // One-character values cost 1 + 32 = 33 bytes each; the limit fits two.
  cfg.ram_limit = 66;

  logger log(dir.path(), cfg);
  log.record(1, "a");
  log.record(2, "b");
  CHECK(log.cached_count() == 2);
  CHECK(log.is_cached(1));
  CHECK(log.is_cached(2));

  // Inserting a third entry triggers the CLOCK sweep: all reference bits are
  // cleared on the first pass and the hand evicts label 1.
  log.record(3, "c");
  CHECK(log.cached_count() == 2);
  CHECK(!log.is_cached(1));  // evicted first, its reference bit was cleared
  CHECK(log.is_cached(2));
  CHECK(log.is_cached(3));

  // read(2) sets its reference bit again; the hand now sits at label 2.
  const auto v2 = log.read(2);
  REQUIRE(v2.has_value());
  CHECK(*v2 == "b");

  // Inserting 4 sweeps from the hand: label 2 gets a second chance (its bit
  // is set), label 3 is evicted. FIFO/insertion order would have evicted 2.
  log.record(4, "d");
  CHECK(log.cached_count() == 2);
  CHECK(log.is_cached(2));
  CHECK(!log.is_cached(3));
  CHECK(log.is_cached(4));

  // Evicted values are still readable from disk.
  const auto v1 = log.read(1);
  REQUIRE(v1.has_value());
  CHECK(*v1 == "a");
  const auto v3 = log.read(3);
  REQUIRE(v3.has_value());
  CHECK(*v3 == "c");
  CHECK(log.size() == 4);

  logger reopened(dir.path(), cfg);
  REQUIRE(reopened.size() == 4);
  CHECK(*reopened.read(1) == "a");
  CHECK(*reopened.read(2) == "b");
  CHECK(*reopened.read(3) == "c");
  CHECK(*reopened.read(4) == "d");
}
