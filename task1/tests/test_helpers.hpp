#pragma once

#include "jilog/error.hpp"
#include "jilog/node.hpp"
#include "jilog/reader.hpp"
#include "jilog/writer.hpp"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

namespace testhelp {

inline jilog::node parse(std::string_view text, std::size_t max_depth = 96) {
  jilog::reader::options opts{};
  opts.max_depth = max_depth;
  return jilog::reader(opts).parse(text);
}

inline std::string dump_compact(const jilog::node& n) {
  return jilog::writer{}.dump(n);
}

inline std::string dump_pretty(const jilog::node& n) {
  jilog::writer::options opts{};
  opts.pretty = true;
  opts.indent = 2;
  return jilog::writer(opts).dump(n);
}

struct error_info {
  std::size_t line = 0;
  std::size_t column = 0;
  std::string message;
};

inline error_info catch_syntax_error(std::string_view text,
                                     std::size_t max_depth = 96) {
  try {
    (void)parse(text, max_depth);
  } catch (const jilog::syntax_error& e) {
    return {e.get_position().line, e.get_position().column, e.what()};
  }
  throw std::runtime_error(
      "expected jilog::syntax_error, but parsing succeeded");
}

inline bool has_error_prefix(const std::string& message, std::size_t line,
                             std::size_t column) {
  const std::string prefix = "ЖИ-1: строка " + std::to_string(line) +
                             ", столбец " + std::to_string(column) + ": ";
  return message.rfind(prefix, 0) == 0;
}

} // namespace testhelp
