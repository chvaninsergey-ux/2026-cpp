#include "doctest/doctest.h"
#include "test_helpers.hpp"

using lablog::error;
using lablog::logger;
namespace fs = std::filesystem;

TEST_CASE("basic record read erase on empty logger") {
  testutil::temp_dir dir("basic_empty");
  logger log(dir.path(), testutil::default_config());

  CHECK(log.size() == 0);
  CHECK(log.read(7) == std::nullopt);
  CHECK(log.erase(7) == std::nullopt);
  CHECK(log.size() == 0);

  CHECK(log.record(7, "42") == std::nullopt);
  CHECK(log.size() == 1);
  REQUIRE(log.read(7).has_value());
  CHECK(*log.read(7) == "42");

  const auto erased = log.erase(7);
  REQUIRE(erased.has_value());
  CHECK(*erased == "42");
  CHECK(log.read(7) == std::nullopt);
  CHECK(log.size() == 0);

  CHECK(log.erase(7) == std::nullopt);
  CHECK(log.size() == 0);
}

TEST_CASE("record returns previous value on overwrite") {
  testutil::temp_dir dir("overwrite");
  logger log(dir.path(), testutil::default_config());

  CHECK(log.record(1, "old") == std::nullopt);
  const auto previous = log.record(1, "new");
  REQUIRE(previous.has_value());
  CHECK(*previous == "old");
  CHECK(log.size() == 1);
  REQUIRE(log.read(1).has_value());
  CHECK(*log.read(1) == "new");
}

TEST_CASE("erase missing label returns nullopt and keeps size") {
  testutil::temp_dir dir("erase_missing");
  logger log(dir.path(), testutil::default_config());

  CHECK(log.record(10, "x") == std::nullopt);
  CHECK(log.record(20, "y") == std::nullopt);
  const std::size_t before = log.size();
  CHECK(log.erase(30) == std::nullopt);
  CHECK(log.size() == before);
  REQUIRE(log.read(10).has_value());
  CHECK(*log.read(10) == "x");
}

TEST_CASE("size after record record erase record") {
  testutil::temp_dir dir("size_seq");
  logger log(dir.path(), testutil::default_config());

  CHECK(log.record(1, "a") == std::nullopt);
  CHECK(log.record(2, "b") == std::nullopt);
  CHECK(log.size() == 2);
  CHECK(log.record(1, "c").has_value());  // перезапись не добавляет метку
  CHECK(log.size() == 2);
  CHECK(log.erase(2).has_value());
  CHECK(log.size() == 1);
  CHECK(log.record(3, "d") == std::nullopt);
  CHECK(log.size() == 2);
}

TEST_CASE("reopen preserves confirmed mutations and tombstone") {
  testutil::temp_dir dir("reopen_tombstone");
  {
    logger log(dir.path(), testutil::default_config());
    CHECK(log.record(1, "a") == std::nullopt);
    CHECK(log.record(2, "b") == std::nullopt);
    CHECK(log.record(3, "c") == std::nullopt);
    CHECK(log.erase(2).has_value());
  }
  {
    logger log(dir.path(), testutil::default_config());
    CHECK(log.size() == 2);
    REQUIRE(log.read(1).has_value());
    CHECK(*log.read(1) == "a");
    CHECK(log.read(2) == std::nullopt);  // tombstone не даёт метке воскреснуть
    REQUIRE(log.read(3).has_value());
    CHECK(*log.read(3) == "c");

    CHECK(log.record(4, "d") == std::nullopt);
    CHECK(log.erase(1).has_value());
  }
  {
    logger log(dir.path(), testutil::default_config());
    CHECK(log.size() == 2);
    CHECK(log.read(1) == std::nullopt);
    REQUIRE(log.read(3).has_value());
    CHECK(*log.read(3) == "c");
    REQUIRE(log.read(4).has_value());
    CHECK(*log.read(4) == "d");
  }
}

TEST_CASE("iterator sorted full range") {
  testutil::temp_dir dir("iterator_sorted");
  logger log(dir.path(), testutil::default_config());

  log.record(5, "e");
  log.record(1, "a");
  log.record(3, "c");
  log.record(2, "b");

  const std::vector<logger::value_type> expected{{1, "a"}, {2, "b"}, {3, "c"}, {5, "e"}};
  CHECK(testutil::collect(log) == expected);

  std::vector<logger::value_type> via_begin_end;
  for (auto it = log.begin(); it != log.end(); ++it) {
    via_begin_end.push_back(*it);
  }
  CHECK(via_begin_end == expected);
}

TEST_CASE("iterator snapshot semantics") {
  testutil::temp_dir dir("iterator_snapshot");
  logger log(dir.path(), testutil::default_config());
  log.record(1, "a");
  log.record(2, "b");
  log.record(3, "c");

  // Итератор фиксирует множество меток при создании; значения читаются при
  // разыменовании. Используйте один объект range, чтобы begin()/end() делили один снимок.
  const logger::label_range range = log.view();
  logger::iterator it = range.begin();
  const logger::iterator last = range.end();

  REQUIRE(*it == logger::value_type{1, "a"});

  // Стирание метки, на которую сейчас указывает итератор, делает невалидным
  // её разыменование, но ++ переходит к следующей живой метке снимка.
  log.erase(1);
  CHECK_THROWS_AS(*it, error);
  ++it;
  REQUIRE(it != last);
  CHECK(*it == logger::value_type{2, "b"});

  // Значения читаются при разыменовании, поэтому обновления видны...
  log.record(2, "B");
  CHECK(*it == logger::value_type{2, "B"});

  // ...стёртые метки, до которых ещё не дошли, пропускаются...
  log.erase(3);
  // ...а метки, добавленные после создания итератора, не входят в снимок.
  log.record(4, "d");

  ++it;
  CHECK(it == last);

  const std::vector<logger::value_type> expected{{2, "B"}, {4, "d"}};
  CHECK(testutil::collect(log) == expected);
}

TEST_CASE("range view bounds") {
  testutil::temp_dir dir("range_bounds");
  logger log(dir.path(), testutil::default_config());
  log.record(10, "ten");
  log.record(20, "twenty");
  log.record(30, "thirty");

  std::vector<logger::value_type> got;
  for (const auto& entry : log.view(10, 30)) {
    got.push_back(entry);
  }
  const std::vector<logger::value_type> expected{{10, "ten"}, {20, "twenty"}};
  CHECK(got == expected);

  got.clear();
  for (const auto& entry : log.view(11, 31)) {
    got.push_back(entry);
  }
  const std::vector<logger::value_type> expected2{{20, "twenty"}, {30, "thirty"}};
  CHECK(got == expected2);

  got.clear();
  for (const auto& entry : log.view(0, 100)) {
    got.push_back(entry);
  }
  const std::vector<logger::value_type> expected3{{10, "ten"}, {20, "twenty"}, {30, "thirty"}};
  CHECK(got == expected3);
}

TEST_CASE("range view empty") {
  testutil::temp_dir dir("range_empty");
  logger log(dir.path(), testutil::default_config());
  log.record(10, "ten");
  log.record(20, "twenty");
  log.record(30, "thirty");

  for (const auto& range :
       {log.view(15, 15), log.view(20, 10), log.view(100, 200), log.view(0, 10)}) {
    std::size_t count = 0;
    for (const auto& entry : range) {
      (void)entry;
      ++count;
    }
    CHECK(count == 0);
  }
}

TEST_CASE("range view single element") {
  testutil::temp_dir dir("range_single");
  logger log(dir.path(), testutil::default_config());
  log.record(10, "ten");
  log.record(20, "twenty");
  log.record(30, "thirty");

  std::vector<logger::value_type> got;
  for (const auto& entry : log.view(10, 11)) {
    got.push_back(entry);
  }
  CHECK(got == std::vector<logger::value_type>{{10, "ten"}});

  got.clear();
  for (const auto& entry : log.view(19, 21)) {
    got.push_back(entry);
  }
  CHECK(got == std::vector<logger::value_type>{{20, "twenty"}});
}
