#include "doctest.h"
#include "test_helpers.hpp"

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <utility>

namespace {

std::string mutate(std::string s, std::mt19937& rng) {
  const int op = static_cast<int>(rng() % 4);
  switch (op) {
  case 0: { // удалить один байт
    if (!s.empty()) {
      const std::size_t pos = rng() % s.size();
      s.erase(pos, 1);
    }
    break;
  }
  case 1: { // вставить случайный байт
    const std::size_t pos = s.empty() ? 0 : rng() % (s.size() + 1);
    const unsigned char byte = static_cast<unsigned char>(rng() % 256);
    s.insert(s.begin() + static_cast<std::ptrdiff_t>(pos),
             static_cast<char>(byte));
    break;
  }
  case 2: { // продублировать фрагмент
    if (!s.empty()) {
      const std::size_t start = rng() % s.size();
      const std::size_t length = 1 + rng() % (s.size() - start);
      const std::string fragment = s.substr(start, length);
      const std::size_t pos = rng() % (s.size() + 1);
      s.insert(pos, fragment);
    }
    break;
  }
  case 3: { // обрезать
    if (!s.empty()) {
      const std::size_t new_size = rng() % s.size();
      s.resize(new_size);
    }
    break;
  }
  default:
    break;
  }
  return s;
}

} // namespace

TEST_CASE("fuzzer: 10000 mutations keep invariant C9 under ASan/UBSan") {
  const std::string base = R"({"a":[1,2.5,"x",true,null],"b":{"c":"\u00e9"}})";
  std::mt19937 rng(0xDEADBEEFU);

  std::size_t accepted = 0;
  std::size_t rejected = 0;
  constexpr int iterations = 10000;

  for (int i = 0; i < iterations; ++i) {
    std::string mutated = base;
    const int rounds = 1 + static_cast<int>(rng() % 3);
    for (int r = 0; r < rounds; ++r) {
      mutated = mutate(std::move(mutated), rng);
    }

    jilog::node parsed;
    bool ok = false;
    try {
      parsed = testhelp::parse(mutated);
      ok = true;
    } catch (const jilog::error&) {
      ++rejected;
    } catch (...) {
      FAIL("non-jilog exception at iteration " << i);
    }

    if (ok) {
      ++accepted;
      const std::string compact = testhelp::dump_compact(parsed);
      const std::string pretty = testhelp::dump_pretty(parsed);
      CHECK(testhelp::parse(compact) == parsed);
      CHECK(testhelp::parse(pretty) == parsed);
    }
  }

  CHECK(accepted + rejected == static_cast<std::size_t>(iterations));
  CHECK(accepted > 0);
  CHECK(rejected > 0);
}
