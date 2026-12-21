#pragma once

#include "jilog/error.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace jilog {

namespace detail {
class table;
}

// Узел документа ЖИ-1. Рекурсивно владеет детьми (RAII, без сырых
// массивов). Списки и таблицы хранятся за unique_ptr, чтобы рекурсивный тип
// определялся корректно; скалярные значения хранятся внутри.
class node {
public:
  enum class kind { blank, flag, number, text, list, table };

  node();
  explicit node(bool value);
  explicit node(std::int64_t value);
  explicit node(double value);
  explicit node(std::string value);
  explicit node(const char* value);

  static node make_list();
  static node make_table();

  node(const node& other);
  node(node&& other) noexcept;
  node& operator=(const node& other);
  node& operator=(node&& other) noexcept;
  ~node();

  kind get_kind() const noexcept;
  bool is_blank() const noexcept;
  bool is_flag() const noexcept;
  bool is_number() const noexcept;
  bool is_integer() const noexcept;
  bool is_text() const noexcept;
  bool is_list() const noexcept;
  bool is_table() const noexcept;

  // Типизированный доступ. Неверный тип узла — type_error.
  bool as_flag() const;
  std::int64_t as_integer() const;
  double as_double() const;
  const std::string& as_text() const;

  // Индексация списка: неверный тип -> type_error, выход за границы ->
  // std::out_of_range.
  const node& operator[](std::size_t index) const;
  node& operator[](std::size_t index);
  // Поиск в таблице: неверный тип -> type_error, нет ключа ->
  // std::out_of_range.
  const node& operator[](const std::string& key) const;
  node& operator[](const std::string& key);

  // Безопасный поиск в таблице, nullptr если ключа нет. Не таблица — ошибка
  // программиста.
  const node* find(std::string_view key) const;
  bool contains(std::string_view key) const;

  // Число элементов/ключей для списка/таблицы; для остальных типов —
  // type_error.
  std::size_t size() const;
  // Ключ по позиции вставки (порядок сохраняется, C6 спеки).
  const std::string& key_at(std::size_t index) const;

  // Изменение: неверный тип узла — type_error.
  node& append(node value); // список
  node& set(std::string key,
            node value); // таблица, побеждает последнее вхождение (B=0)
  void clear();          // сделать узлом blank

  friend bool operator==(const node& lhs, const node& rhs);
  friend bool operator!=(const node& lhs, const node& rhs);

private:
  kind kind_ = kind::blank;
  bool flag_ = false;
  bool number_is_integer_ = true;
  std::int64_t integer_ = 0;
  double real_ = 0.0;
  std::string text_;
  std::unique_ptr<std::vector<node>> list_;
  std::unique_ptr<detail::table> table_;
};

bool operator==(const node& lhs, const node& rhs);
bool operator!=(const node& lhs, const node& rhs);

} // namespace jilog
