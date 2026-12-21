#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>

namespace jilog {

// Координата в исходнике, нумерация с 1. Столбцы считаются в кодовых позициях
// (см. §4.2).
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

// Дефект текста ЖИ-1. Текст сообщения всегда следует шаблону §4.8.
class syntax_error : public error {
public:
  syntax_error(position pos, const std::string& reason);
};

// Неверный типизированный доступ к узлу (as_flag() у числа и т.п.).
class type_error : public error {
public:
  explicit type_error(const std::string& reason);
};

} // namespace jilog
