#pragma once

#include "jilog/node.hpp"

#include <cstddef>
#include <ostream>
#include <string>

namespace jilog {

// Writes a node in canonical ЖИ-1 form. Variant 8: D = 1 (non-ASCII is
// escaped with \uXXXX), A = 2 (real numbers use exponential form).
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

// Compact canonical form on a stream.
std::ostream& operator<<(std::ostream& os, const node& n);

} // namespace jilog
