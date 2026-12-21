#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "test_helpers.hpp"

using lablog::logger;

namespace {

using model_t = std::map<std::uint64_t, std::string>;

void compare_with_model(const logger& log, const model_t& model, std::mt19937& rng) {
  REQUIRE(log.size() == model.size());

  // Полный обход по порядку должен точно совпадать с моделью.
  const std::vector<logger::value_type> expected(model.begin(), model.end());
  CHECK(testutil::collect(log) == expected);

  // Каждая живая метка возвращает своё текущее значение.
  for (const auto& [label, value] : model) {
    const auto got = log.read(label);
    REQUIRE(got.has_value());
    CHECK(*got == value);
  }

  // Случайная выборка может задеть и отсутствующие метки.
  for (int i = 0; i < 16; ++i) {
    const std::uint64_t label = rng() % 150;
    const auto got = log.read(label);
    const auto it = model.find(label);
    if (it == model.end()) {
      CHECK(!got.has_value());
    } else {
      REQUIRE(got.has_value());
      CHECK(*got == it->second);
    }
  }
}

void run_oracle(std::uint32_t seed, int ops) {
  testutil::temp_dir dir("oracle_" + std::to_string(seed));
  lablog::config cfg = testutil::default_config();
  cfg.ram_limit = 160;        // намеренно мал: заставляет вытеснять на диск
  cfg.fsync_batch = 1000000;  // у политики fsync есть отдельный тест

  std::mt19937 rng(seed);
  model_t model;

  {
    logger log(dir.path(), cfg);
    for (int i = 0; i < ops; ++i) {
      CAPTURE(seed);
      CAPTURE(i);
      const std::uint64_t label = rng() % 100;
      const unsigned choice = rng() % 10;

      if (choice < 5) {  // запись
        const std::size_t len = rng() % 20;
        std::string value;
        value.reserve(len);
        for (std::size_t k = 0; k < len; ++k) {
          value.push_back(static_cast<char>('a' + rng() % 26));
        }
        const auto previous = log.record(label, value);
        const auto it = model.find(label);
        if (it == model.end()) {
          CHECK(!previous.has_value());
        } else {
          REQUIRE(previous.has_value());
          CHECK(*previous == it->second);
        }
        model[label] = value;
      } else if (choice < 7) {  // стирание
        const auto previous = log.erase(label);
        const auto it = model.find(label);
        if (it == model.end()) {
          CHECK(!previous.has_value());
        } else {
          REQUIRE(previous.has_value());
          CHECK(*previous == it->second);
          model.erase(it);
        }
      } else {  // чтение
        const auto value = log.read(label);
        const auto it = model.find(label);
        if (it == model.end()) {
          CHECK(!value.has_value());
        } else {
          REQUIRE(value.has_value());
          CHECK(*value == it->second);
        }
      }

      // После каждой операции: size, полный обход по порядку и случайные чтения
      // должны совпадать с моделью в памяти.
      REQUIRE(log.size() == model.size());
      {
        const std::vector<logger::value_type> expected(model.begin(), model.end());
        CHECK(testutil::collect(log) == expected);
      }
      for (int k = 0; k < 2; ++k) {
        const std::uint64_t sample = rng() % 120;
        const auto value = log.read(sample);
        const auto it = model.find(sample);
        if (it == model.end()) {
          CHECK(!value.has_value());
        } else {
          REQUIRE(value.has_value());
          CHECK(*value == it->second);
        }
      }
    }
    compare_with_model(log, model, rng);
  }

  // Переоткрываем и сравниваем всё состояние, затем выполняем ещё операции.
  {
    logger log(dir.path(), cfg);
    compare_with_model(log, model, rng);

    for (int i = 0; i < 300; ++i) {
      CAPTURE(seed);
      CAPTURE(i);
      const std::uint64_t label = rng() % 100;
      if ((rng() % 3) != 0) {
        const std::string value = "reopen_" + std::to_string(i);
        const auto previous = log.record(label, value);
        const auto it = model.find(label);
        if (it == model.end()) {
          CHECK(!previous.has_value());
        } else {
          REQUIRE(previous.has_value());
          CHECK(*previous == it->second);
        }
        model[label] = value;
      } else {
        const auto previous = log.erase(label);
        const auto it = model.find(label);
        if (it == model.end()) {
          CHECK(!previous.has_value());
        } else {
          REQUIRE(previous.has_value());
          CHECK(*previous == it->second);
          model.erase(it);
        }
      }
      REQUIRE(log.size() == model.size());
    }
    compare_with_model(log, model, rng);
  }

  // Второе переоткрытие после дополнительных операций.
  {
    logger log(dir.path(), cfg);
    compare_with_model(log, model, rng);
  }
}

}  // namespace

TEST_CASE("oracle random ops match model") {
  run_oracle(1, 3000);
  run_oracle(7, 2500);
  run_oracle(42, 2000);
}
