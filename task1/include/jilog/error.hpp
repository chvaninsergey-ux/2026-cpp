#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>

namespace jilog {

// 1-based source coordinate. Columns are counted in code points (see spec 4.2).
struct position {
  std::size_t line = 1;
  std::size_t column = 1;
};

class error : public std::runtime_error {
public:
  explicit error(std::string message);
  error(std::string message, position pos);

  bool has_position() const noexcept {
    return has_position_;
  }
  const position& get_position() const noexcept {
    return pos_;
  }

private:
  position pos_{};
  bool has_position_ = false;
};

// Defect of ЖИ-1 text. The message always follows the spec 4.8 template.
class syntax_error : public error {
public:
  syntax_error(position pos, const std::string& reason);
};

// Wrong typed access to a node (as_flag() on a number, etc.).
class type_error : public error {
public:
  explicit type_error(const std::string& reason);
};

} // namespace jilog
