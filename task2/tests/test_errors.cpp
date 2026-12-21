#include <filesystem>
#include <stdexcept>
#include <type_traits>

#include "doctest/doctest.h"
#include "test_helpers.hpp"

using lablog::corrupt_error;
using lablog::error;
using lablog::io_error;
using lablog::logger;
using lablog::unknown_version;
namespace fs = std::filesystem;

TEST_CASE("io_error on unwritable directory") {
  testutil::temp_dir dir("io_unwritable");

  SUBCASE("path component is a regular file") {
    const fs::path blocker = dir.path() / "blocker";
    testutil::write_bytes(blocker, {1, 2, 3});
    CHECK_THROWS_AS(logger(blocker / "sub", testutil::default_config()), io_error);
    try {
      logger log(blocker / "sub", testutil::default_config());
      FAIL("constructor must throw io_error");
    } catch (const io_error& e) {
      CHECK(e.code() != 0);
    }
  }

  SUBCASE("read-only directory") {
    if (::geteuid() == 0) {
      return;  // root обходит проверки прав
    }
    const fs::path ro = dir.path() / "readonly";
    fs::create_directories(ro);
    fs::permissions(ro, fs::perms::owner_read | fs::perms::owner_exec, fs::perm_options::replace);
    CHECK_THROWS_AS(logger(ro, testutil::default_config()), io_error);
    fs::permissions(ro, fs::perms::owner_all, fs::perm_options::replace);
  }

  SUBCASE("directory path is an existing regular file") {
    const fs::path file = dir.path() / "plain";
    testutil::write_bytes(file, {1, 2, 3});
    CHECK_THROWS_AS(logger(file, testutil::default_config()), io_error);
  }
}

TEST_CASE("io_error injected write poisons logger and leaves memory unchanged") {
  testutil::temp_dir dir("io_injected");
  {
    lablog::config cfg = testutil::default_config();
    cfg.fault.type = lablog::fault_action::kind::short_write;
    cfg.fault.max_bytes = 3;
    logger log(dir.path(), cfg);

    CHECK_THROWS_AS(log.record(1, "a"), io_error);
    // C1: неудачная запись в журнал — мутация не применяется в памяти.
    CHECK(log.size() == 0);
    CHECK(log.read(1) == std::nullopt);
    // После ошибки ввода-вывода регистратор отравлен и отказывает в дальнейших мутациях.
    CHECK_THROWS_AS(log.record(2, "b"), io_error);
    CHECK_THROWS_AS(log.erase(1), io_error);
    CHECK(log.size() == 0);
  }

  // Переоткрытие: оборванная 3-байтовая запись отбрасывается, база пуста.
  {
    logger log(dir.path(), testutil::default_config());
    CHECK(log.size() == 0);
    CHECK(log.journal_size() == 16);
    CHECK(log.record(1, "a") == std::nullopt);
  }
  logger reopened(dir.path(), testutil::default_config());
  REQUIRE(reopened.size() == 1);
  const auto v = reopened.read(1);
  REQUIRE(v.has_value());
  CHECK(*v == "a");
}

TEST_CASE("error hierarchy") {
  static_assert(std::is_base_of_v<std::exception, error>);
  static_assert(std::is_base_of_v<error, io_error>);
  static_assert(std::is_base_of_v<error, corrupt_error>);
  static_assert(std::is_base_of_v<corrupt_error, unknown_version>);
  static_assert(std::is_base_of_v<error, unknown_version>);
  static_assert(std::is_base_of_v<std::runtime_error, error>);

  // Любое исключение библиотеки ловится как lablog::error / std::exception.
  bool caught_io = false;
  try {
    throw io_error("disk", 5);
  } catch (const error& e) {
    caught_io = true;
    CHECK(std::string(e.what()).find("disk") != std::string::npos);
  }
  CHECK(caught_io);

  bool caught_corrupt = false;
  try {
    throw corrupt_error("bad", 42);
  } catch (const corrupt_error& e) {
    caught_corrupt = true;
    CHECK(e.offset() == 42);
  }
  CHECK(caught_corrupt);

  bool caught_by_std_exception = false;
  try {
    throw unknown_version(9, 4);
  } catch (const std::exception& e) {
    caught_by_std_exception = true;
    CHECK(std::string(e.what()).find("version") != std::string::npos);
  }
  CHECK(caught_by_std_exception);

  // unknown_version ловится как corrupt_error при реальном вызове конструктора.
  testutil::temp_dir dir("hierarchy_unknown");
  std::vector<std::uint8_t> header(16, 0);
  header[0] = 'L';
  header[1] = 'A';
  header[2] = 'B';
  header[3] = 'L';
  header[4] = 2;
  testutil::write_bytes(dir.path() / "journal.bin", header);
  bool caught_as_corrupt = false;
  try {
    logger log(dir.path(), testutil::default_config());
  } catch (const corrupt_error&) {
    caught_as_corrupt = true;
  }
  CHECK(caught_as_corrupt);
}
