#pragma once

#include "jilog/node.hpp"

#include <cstddef>
#include <ostream>
#include <string>

namespace jilog {

// Запись узла в канонической форме ЖИ-1. Вариант 8: D = 1 (не-ASCII
// экранируется как \uXXXX), A = 2 (вещественные — в экспоненциальной форме).
class writer {
public:
  struct options {
    bool pretty = false;
    std::size_t indent = 2;
  };

  writer();
  explicit writer(options opts);

  std::string dump(const node& n) const;

private:
  options opts_;
};

// Компактная каноническая форма в поток.
std::ostream& operator<<(std::ostream& os, const node& n);

} // namespace jilog
