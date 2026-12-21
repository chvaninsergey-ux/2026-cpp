#pragma once

#include "jilog/node.hpp"

#include <cstddef>
#include <istream>
#include <string>
#include <string_view>

namespace jilog {

// Parses ЖИ-1. Personalized parameters fixed by variant 8:
// A = 2 (two numeric types, exponential output), B = 0 (last duplicate wins),
// C = 2 (trailing comma allowed), E default max_depth = 96.
class reader {
public:
  struct options {
    std::size_t max_depth = 96;
  };

  reader();
  explicit reader(options opts);

  node parse(std::string_view text);
  node parse_stream(std::istream& in);

private:
  options opts_;
};

} // namespace jilog
