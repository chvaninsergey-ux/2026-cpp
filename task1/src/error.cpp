#include "jilog/error.hpp"

#include <string>
#include <utility>

namespace jilog {

namespace {
std::string make_syntax_message(position pos, const std::string& reason) {
  return "ЖИ-1: строка " + std::to_string(pos.line) + ", столбец " +
         std::to_string(pos.column) + ": " + reason;
}
} // namespace

error::error(std::string message) : std::runtime_error(std::move(message)) {
}

error::error(std::string message, position pos)
    : std::runtime_error(std::move(message)), pos_(pos), has_position_(true) {
}

syntax_error::syntax_error(position pos, const std::string& reason)
    : error(make_syntax_message(pos, reason), pos) {
}

type_error::type_error(const std::string& reason)
    : error("jilog: type error: " + reason) {
}

} // namespace jilog
