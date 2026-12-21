#pragma once

#include "jilog/node.hpp"

#include <cstddef>
#include <istream>
#include <string>
#include <string_view>

namespace jilog {

// Разбор ЖИ-1. Персонализированные параметры варианта 8:
// A = 2 (два числовых типа, экспоненциальная запись), B = 0 (побеждает
// последний дубликат), C = 2 (висячая запятая разрешена), E: max_depth по
// умолчанию = 96.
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
