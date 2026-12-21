#include "jilog/node.hpp"

#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace jilog::detail {

struct string_hash {
  using is_transparent = void;
  std::size_t operator()(std::string_view sv) const noexcept {
    return std::hash<std::string_view>{}(sv);
  }
  std::size_t operator()(const std::string& s) const noexcept {
    return std::hash<std::string_view>{}(s);
  }
};

struct string_equal {
  using is_transparent = void;
  bool operator()(std::string_view a, std::string_view b) const noexcept {
    return a == b;
  }
};

// Таблица с сохранением порядка вставки и поиском по ключу в среднем за O(1).
class table {
public:
  void set_last(std::string key, node value) {
    auto it = index_.find(std::string_view(key));
    if (it != index_.end()) {
      values_[it->second] = std::move(value);
      return;
    }
    const std::size_t pos = values_.size();
    index_.emplace(key, pos);
    keys_.push_back(std::move(key));
    values_.push_back(std::move(value));
  }

  const node* find(std::string_view key) const noexcept {
    auto it = index_.find(key);
    if (it == index_.end()) {
      return nullptr;
    }
    return &values_[it->second];
  }

  std::size_t size() const noexcept {
    return values_.size();
  }

  const std::string& key_at(std::size_t i) const {
    return keys_.at(i);
  }
  const node& value_at(std::size_t i) const {
    return values_.at(i);
  }
  node& value_at(std::size_t i) {
    return values_.at(i);
  }

private:
  std::vector<std::string> keys_;
  std::vector<node> values_;
  std::unordered_map<std::string, std::size_t, string_hash, string_equal>
      index_;
};

} // namespace jilog::detail

namespace jilog {

node::node() = default;

node::node(bool value) : kind_(kind::flag), flag_(value) {
}

node::node(std::int64_t value)
    : kind_(kind::number), number_is_integer_(true), integer_(value) {
}

node::node(double value)
    : kind_(kind::number), number_is_integer_(false), real_(value) {
}

node::node(std::string value) : kind_(kind::text), text_(std::move(value)) {
}

node::node(const char* value) : kind_(kind::text), text_(value) {
}

node node::make_list() {
  node n;
  n.kind_ = kind::list;
  n.list_ = std::make_unique<std::vector<node>>();
  return n;
}

node node::make_table() {
  node n;
  n.kind_ = kind::table;
  n.table_ = std::make_unique<detail::table>();
  return n;
}

node::node(const node& other)
    : kind_(other.kind_), flag_(other.flag_),
      number_is_integer_(other.number_is_integer_), integer_(other.integer_),
      real_(other.real_), text_(other.text_),
      list_(other.list_ ? std::make_unique<std::vector<node>>(*other.list_)
                        : nullptr),
      table_(other.table_ ? std::make_unique<detail::table>(*other.table_)
                          : nullptr) {
}

node::node(node&& other) noexcept
    : kind_(other.kind_), flag_(other.flag_),
      number_is_integer_(other.number_is_integer_), integer_(other.integer_),
      real_(other.real_), text_(std::move(other.text_)),
      list_(std::move(other.list_)), table_(std::move(other.table_)) {
  other.kind_ = kind::blank;
  other.flag_ = false;
  other.number_is_integer_ = true;
  other.integer_ = 0;
  other.real_ = 0.0;
  other.text_.clear();
}

node& node::operator=(const node& other) {
  if (this != &other) {
    node copy(other);
    *this = std::move(copy);
  }
  return *this;
}

node& node::operator=(node&& other) noexcept {
  if (this != &other) {
    kind_ = other.kind_;
    flag_ = other.flag_;
    number_is_integer_ = other.number_is_integer_;
    integer_ = other.integer_;
    real_ = other.real_;
    text_ = std::move(other.text_);
    list_ = std::move(other.list_);
    table_ = std::move(other.table_);
    other.kind_ = kind::blank;
    other.flag_ = false;
    other.number_is_integer_ = true;
    other.integer_ = 0;
    other.real_ = 0.0;
    other.text_.clear();
  }
  return *this;
}

node::~node() = default;

node::kind node::get_kind() const noexcept {
  return kind_;
}
bool node::is_blank() const noexcept {
  return kind_ == kind::blank;
}
bool node::is_flag() const noexcept {
  return kind_ == kind::flag;
}
bool node::is_number() const noexcept {
  return kind_ == kind::number;
}
bool node::is_integer() const noexcept {
  return kind_ == kind::number && number_is_integer_;
}
bool node::is_text() const noexcept {
  return kind_ == kind::text;
}
bool node::is_list() const noexcept {
  return kind_ == kind::list;
}
bool node::is_table() const noexcept {
  return kind_ == kind::table;
}

bool node::as_flag() const {
  if (kind_ != kind::flag) {
    throw type_error("as_flag(): узел не является флагом");
  }
  return flag_;
}

std::int64_t node::as_integer() const {
  if (kind_ != kind::number || !number_is_integer_) {
    throw type_error("as_integer(): узел не является целым числом");
  }
  return integer_;
}

double node::as_double() const {
  if (kind_ != kind::number) {
    throw type_error("as_double(): узел не является числом");
  }
  return number_is_integer_ ? static_cast<double>(integer_) : real_;
}

const std::string& node::as_text() const {
  if (kind_ != kind::text) {
    throw type_error("as_text(): узел не является строкой");
  }
  return text_;
}

const node& node::operator[](std::size_t index) const {
  if (kind_ != kind::list) {
    throw type_error("operator[](index): узел не является списком");
  }
  if (index >= list_->size()) {
    throw std::out_of_range("jilog: индекс списка вне диапазона");
  }
  return (*list_)[index];
}

node& node::operator[](std::size_t index) {
  return const_cast<node&>(std::as_const(*this)[index]);
}

const node& node::operator[](const std::string& key) const {
  if (kind_ != kind::table) {
    throw type_error("operator[](key): узел не является таблицей");
  }
  const node* found = table_->find(key);
  if (found == nullptr) {
    throw std::out_of_range("jilog: ключ не найден: " + key);
  }
  return *found;
}

node& node::operator[](const std::string& key) {
  return const_cast<node&>(std::as_const(*this)[key]);
}

const node* node::find(std::string_view key) const {
  if (kind_ != kind::table) {
    throw type_error("find(): узел не является таблицей");
  }
  return table_->find(key);
}

bool node::contains(std::string_view key) const {
  if (kind_ != kind::table) {
    throw type_error("contains(): узел не является таблицей");
  }
  return table_->find(key) != nullptr;
}

std::size_t node::size() const {
  if (kind_ == kind::list) {
    return list_->size();
  }
  if (kind_ == kind::table) {
    return table_->size();
  }
  throw type_error("size(): узел не является списком или таблицей");
}

const std::string& node::key_at(std::size_t index) const {
  if (kind_ != kind::table) {
    throw type_error("key_at(): узел не является таблицей");
  }
  return table_->key_at(index);
}

node& node::append(node value) {
  if (kind_ != kind::list) {
    throw type_error("append(): узел не является списком");
  }
  list_->push_back(std::move(value));
  return *this;
}

node& node::set(std::string key, node value) {
  if (kind_ != kind::table) {
    throw type_error("set(): узел не является таблицей");
  }
  table_->set_last(std::move(key), std::move(value));
  return *this;
}

void node::clear() {
  kind_ = kind::blank;
  flag_ = false;
  number_is_integer_ = true;
  integer_ = 0;
  real_ = 0.0;
  text_.clear();
  list_.reset();
  table_.reset();
}

bool operator==(const node& lhs, const node& rhs) {
  if (lhs.kind_ != rhs.kind_) {
    return false;
  }
  switch (lhs.kind_) {
  case node::kind::blank:
    return true;
  case node::kind::flag:
    return lhs.flag_ == rhs.flag_;
  case node::kind::number:
    if (lhs.number_is_integer_ != rhs.number_is_integer_) {
      return false;
    }
    return lhs.number_is_integer_ ? lhs.integer_ == rhs.integer_
                                  : lhs.real_ == rhs.real_;
  case node::kind::text:
    return lhs.text_ == rhs.text_;
  case node::kind::list:
    return *lhs.list_ == *rhs.list_;
  case node::kind::table: {
    if (lhs.table_->size() != rhs.table_->size()) {
      return false;
    }
    for (std::size_t i = 0; i < lhs.table_->size(); ++i) {
      if (lhs.table_->key_at(i) != rhs.table_->key_at(i) ||
          !(lhs.table_->value_at(i) == rhs.table_->value_at(i))) {
        return false;
      }
    }
    return true;
  }
  }
  return false;
}

bool operator!=(const node& lhs, const node& rhs) {
  return !(lhs == rhs);
}

} // namespace jilog
