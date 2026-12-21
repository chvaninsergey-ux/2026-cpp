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

// A node of a ЖИ-1 document. Owns its children recursively (RAII, no raw
// arrays). Lists and tables live behind unique_ptr so the recursive type can
// be defined cleanly; scalar values are stored inline.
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

  // Typed access. Wrong kind throws type_error.
  bool as_flag() const;
  std::int64_t as_integer() const;
  double as_double() const;
  const std::string& as_text() const;

  // List indexing: wrong kind -> type_error, out of range -> std::out_of_range.
  const node& operator[](std::size_t index) const;
  node& operator[](std::size_t index);
  // Table lookup: wrong kind -> type_error, missing key -> std::out_of_range.
  const node& operator[](const std::string& key) const;
  node& operator[](const std::string& key);

  // Safe table lookup, nullptr if absent. Non-table is a programmer error.
  const node* find(std::string_view key) const;
  bool contains(std::string_view key) const;

  // Number of elements/keys for list/table; other kinds throw type_error.
  std::size_t size() const;
  // Key by insertion position (order is preserved, spec C6).
  const std::string& key_at(std::size_t index) const;

  // Mutation: wrong kind throws type_error.
  node& append(node value);               // list
  node& set(std::string key, node value); // table, last occurrence wins (B=0)
  void clear();                           // turn into blank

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
