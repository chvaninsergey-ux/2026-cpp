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
  cfg.ram_limit = 100;  // вмещает не больше одного значения в кэше (каждое >= 52 байт)

  {
    logger log(dir.path(), cfg);
    for (std::uint64_t label = 0; label < 200; ++label) {
      CHECK(log.record(label, value_for(label)) == std::nullopt);
    }
    CHECK(log.size() == 200);
    CHECK(log.cached_count() <= 1);
    CHECK(log.journal_size() > 16);

    // Ранние метки вытеснены из ОЗУ...
    CHECK(!log.is_cached(0));
    const std::size_t journal_before = log.journal_size();

    // ...но по-прежнему читаются с диска с правильным значением.
    for (std::uint64_t label = 0; label < 200; ++label) {
      const auto value = log.read(label);
      REQUIRE(value.has_value());
      CHECK(*value == value_for(label));
    }
    // Чтение не меняет журнал; вытеснение никогда не удаляет данные.
    CHECK(log.size() == 200);
    CHECK(log.journal_size() == journal_before);
    CHECK(log.cached_count() <= 1);
  }

  // Переоткрытие: ничего не потеряно.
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
  // Однобуквенные значения весят 1 + 32 = 33 байта; в лимит помещаются два.
  cfg.ram_limit = 66;

  logger log(dir.path(), cfg);
  log.record(1, "a");
  log.record(2, "b");
  CHECK(log.cached_count() == 2);
  CHECK(log.is_cached(1));
  CHECK(log.is_cached(2));

  // Вставка третьей записи запускает проход CLOCK: все биты ссылок
  // сбрасываются за первый проход, и hand вытесняет метку 1.
  log.record(3, "c");
  CHECK(log.cached_count() == 2);
  CHECK(!log.is_cached(1));  // вытеснена первой, её бит ссылки был сброшен
  CHECK(log.is_cached(2));
  CHECK(log.is_cached(3));

  // read(2) снова ставит бит ссылки; теперь hand стоит на метке 2.
  const auto v2 = log.read(2);
  REQUIRE(v2.has_value());
  CHECK(*v2 == "b");

  // Вставка 4 выполняет проход от hand: метка 2 получает второй шанс (её бит
  // установлен), метка 3 вытесняется. FIFO/порядок вставки вытеснил бы 2.
  log.record(4, "d");
  CHECK(log.cached_count() == 2);
  CHECK(log.is_cached(2));
  CHECK(!log.is_cached(3));
  CHECK(log.is_cached(4));

  // Вытесненные значения по-прежнему читаются с диска.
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
