#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "lablog/crc32.hpp"
#include "test_helpers.hpp"

using lablog::corrupt_error;
using lablog::logger;
using lablog::unknown_version;
namespace fs = std::filesystem;

namespace {

std::vector<std::uint8_t> header_bytes(std::uint32_t version) {
  std::vector<std::uint8_t> h(16, 0);
  h[0] = 'L';
  h[1] = 'A';
  h[2] = 'B';
  h[3] = 'L';
  h[4] = static_cast<std::uint8_t>(version & 0xFFu);
  h[5] = static_cast<std::uint8_t>((version >> 8) & 0xFFu);
  h[6] = static_cast<std::uint8_t>((version >> 16) & 0xFFu);
  h[7] = static_cast<std::uint8_t>((version >> 24) & 0xFFu);
  return h;
}

std::vector<std::uint8_t> concat(std::vector<std::uint8_t> a, const std::vector<std::uint8_t>& b) {
  a.insert(a.end(), b.begin(), b.end());
  return a;
}

const std::vector<std::uint8_t> kControlSeq1 = {
    0x4C, 0x41, 0x42, 0x4C, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x0F, 0x00, 0x00, 0x00, 0x01, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x02, 0x00, 0x00, 0x00, 0x34, 0x32, 0x69, 0x06, 0xA0, 0xAB, 0x00};

const std::vector<std::uint8_t> kControlSeq2Extra = {
    0x09, 0x00, 0x00, 0x00, 0x02, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x9D, 0x0D, 0xEE, 0x78, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

}  // namespace

TEST_CASE("crc32 test vectors") {
  const std::uint8_t dummy = 0;
  CHECK(lablog::crc32(&dummy, 0) == 0x00000000u);

  const std::string s1 = "123456789";
  CHECK(lablog::crc32(reinterpret_cast<const std::uint8_t*>(s1.data()), s1.size()) == 0xCBF43926u);

  const std::string s2 = "The quick brown fox jumps over the lazy dog";
  CHECK(lablog::crc32(reinterpret_cast<const std::uint8_t*>(s2.data()), s2.size()) == 0x414FA339u);
}

TEST_CASE("unknown version rejected") {
  testutil::temp_dir dir("unknown_version");
  testutil::write_bytes(dir.path() / "journal.bin", header_bytes(2));

  CHECK_THROWS_AS(logger(dir.path(), testutil::default_config()), unknown_version);
  try {
    logger log(dir.path(), testutil::default_config());
    FAIL("constructor must throw");
  } catch (const unknown_version& e) {
    CHECK(e.version() == 2u);
    CHECK(e.offset() == 4u);
  } catch (...) {
    FAIL("expected unknown_version");
  }
  // unknown_version is also a corrupt_error and a lablog::error.
  CHECK_THROWS_AS(logger(dir.path(), testutil::default_config()), corrupt_error);
  CHECK_THROWS_AS(logger(dir.path(), testutil::default_config()), lablog::error);
}

TEST_CASE("header damage rejected") {
  SUBCASE("bad magic") {
    testutil::temp_dir dir("bad_magic");
    auto h = header_bytes(1);
    h[0] = 'X';
    testutil::write_bytes(dir.path() / "journal.bin", h);
    CHECK_THROWS_AS(logger(dir.path(), testutil::default_config()), corrupt_error);
  }
  SUBCASE("non-zero reserved bytes") {
    testutil::temp_dir dir("bad_reserved");
    auto h = header_bytes(1);
    h[12] = 0x7F;
    testutil::write_bytes(dir.path() / "journal.bin", h);
    CHECK_THROWS_AS(logger(dir.path(), testutil::default_config()), corrupt_error);
  }
  SUBCASE("garbage short header") {
    testutil::temp_dir dir("short_garbage");
    testutil::write_bytes(dir.path() / "journal.bin", {'X', 'Y', 'Z'});
    CHECK_THROWS_AS(logger(dir.path(), testutil::default_config()), corrupt_error);
  }
  SUBCASE("torn header prefix is completed") {
    testutil::temp_dir dir("short_prefix");
    const auto full = header_bytes(1);
    testutil::write_bytes(dir.path() / "journal.bin",
                          std::vector<std::uint8_t>(full.begin(), full.begin() + 8));
    logger log(dir.path(), testutil::default_config());
    CHECK(log.size() == 0);
    CHECK(log.journal_size() == 16);
    CHECK(testutil::read_bytes(dir.path() / "journal.bin") == full);
  }
}

TEST_CASE("control_seq_1") {
  testutil::temp_dir dir("control_seq_1");
  {
    logger log(dir.path(), testutil::default_config());
    CHECK(log.record(17, "42") == std::nullopt);
    CHECK(log.journal_size() == kControlSeq1.size());
  }
  const auto bytes = testutil::read_bytes(dir.path() / "journal.bin");
  REQUIRE(bytes.size() == kControlSeq1.size());
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    CAPTURE(i);
    CHECK(bytes[i] == kControlSeq1[i]);
  }
  CHECK(bytes == kControlSeq1);

  logger reopened(dir.path(), testutil::default_config());
  REQUIRE(reopened.read(17).has_value());
  CHECK(*reopened.read(17) == "42");
}

TEST_CASE("control_seq_2") {
  testutil::temp_dir dir("control_seq_2");
  {
    logger log(dir.path(), testutil::default_config());
    CHECK(log.record(17, "42") == std::nullopt);
    const auto erased = log.erase(17);
    REQUIRE(erased.has_value());
    CHECK(*erased == "42");
    CHECK(log.journal_size() == kControlSeq1.size() + kControlSeq2Extra.size());
  }
  const auto expected = concat(kControlSeq1, kControlSeq2Extra);
  const auto bytes = testutil::read_bytes(dir.path() / "journal.bin");
  REQUIRE(bytes.size() == expected.size());
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    CAPTURE(i);
    CHECK(bytes[i] == expected[i]);
  }
  CHECK(bytes == expected);

  logger reopened(dir.path(), testutil::default_config());
  CHECK(reopened.read(17) == std::nullopt);
  CHECK(reopened.size() == 0);
  CHECK(reopened.journal_size() == expected.size());
}

TEST_CASE("padding not included in payload length") {
  testutil::temp_dir dir("padding_length");
  logger log(dir.path(), testutil::default_config());

  // Empty value: payload = 1 + 8 + 4 = 13, record = 4 + 13 + 4 = 21 -> 24.
  CHECK(log.record(1, "") == std::nullopt);
  CHECK(log.journal_size() == 16 + 24);
  auto bytes = testutil::read_bytes(dir.path() / "journal.bin");
  REQUIRE(bytes.size() == 16 + 24);
  // u32 length field at offset 16 is the payload length, without padding.
  CHECK(bytes[16] == 13);
  CHECK(bytes[17] == 0);
  CHECK(bytes[18] == 0);
  CHECK(bytes[19] == 0);
  // Three padding zero bytes at the end.
  CHECK(bytes[37] == 0);
  CHECK(bytes[38] == 0);
  CHECK(bytes[39] == 0);

  // Value "hello" (5): payload = 18, record = 26 -> 32.
  CHECK(log.record(2, "hello") == std::nullopt);
  CHECK(log.journal_size() == 16 + 24 + 32);
  bytes = testutil::read_bytes(dir.path() / "journal.bin");
  REQUIRE(bytes.size() == 16 + 24 + 32);
  CHECK(bytes[40] == 18);
  CHECK(testutil::record_size(5) == 32);
}

TEST_CASE("crc covers payload only, not padding") {
  testutil::temp_dir dir("crc_payload_only");
  {
    logger log(dir.path(), testutil::default_config());
    log.record(5, "hello");  // record size 32, 6 padding bytes
  }
  const fs::path journal_path = dir.path() / "journal.bin";
  auto bytes = testutil::read_bytes(journal_path);
  REQUIRE(bytes.size() == 16 + 32);
  bytes.back() = 0xFF;  // damage a padding byte, payload and CRC stay intact
  testutil::write_bytes(journal_path, bytes);

  logger reopened(dir.path(), testutil::default_config());
  REQUIRE(reopened.read(5).has_value());
  CHECK(*reopened.read(5) == "hello");
  CHECK(reopened.journal_size() == 16 + 32);
}

TEST_CASE("tombstone is written to journal and survives reopen") {
  testutil::temp_dir dir("tombstone_journal");
  {
    logger log(dir.path(), testutil::default_config());
    log.record(1, "x");
    log.erase(1);
  }
  const auto bytes = testutil::read_bytes(dir.path() / "journal.bin");
  // First record: 4 + (1+8+4+1) + 4 = 22 -> 24 bytes; second record starts at 16+24.
  REQUIRE(bytes.size() == 16 + 24 + 24);
  CHECK(bytes[16 + 24 + 4] == 0x02);  // tombstone opcode in the journal

  logger reopened(dir.path(), testutil::default_config());
  CHECK(reopened.read(1) == std::nullopt);
  CHECK(reopened.size() == 0);
}

TEST_CASE("journal replay applies records in file order") {
  testutil::temp_dir dir("replay_order");
  {
    logger log(dir.path(), testutil::default_config());
    CHECK(log.record(1, "first") == std::nullopt);
    const auto old = log.record(1, "second");
    REQUIRE(old.has_value());
    CHECK(*old == "first");
    CHECK(log.erase(1).has_value());
    CHECK(log.record(1, "third") == std::nullopt);
  }
  logger reopened(dir.path(), testutil::default_config());
  REQUIRE(reopened.read(1).has_value());
  CHECK(*reopened.read(1) == "third");
  CHECK(reopened.size() == 1);
}
