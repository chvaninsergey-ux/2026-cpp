#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "lablog/error.hpp"
#include "lablog/journal.hpp"

namespace lablog {

// Конфигурация экземпляра регистратора.
struct config {
  // Бюджет ОЗУ для кэшированных значений (M = 2, вытеснение CLOCK). Каждая
  // кэшированная метка учитывается как value.size() + 32 байта накладных
  // расходов; индекс меток всегда хранится в памяти.
  std::size_t ram_limit = 1024 * 1024;
  // F = 1: групповой fsync после стольких мутаций (вариант 8: N = 4).
  std::size_t fsync_batch = 4;
  // Одноразовый хук инъекции отказа для тестов краха (§6.3).
  fault_action fault{};
};

// Однопоточный регистратор измерений: сначала журнал, затем память.
class logger {
 public:
  using label_t = std::uint64_t;  // K = 1
  using value_t = std::string;
  using value_type = std::pair<label_t, value_t>;

  explicit logger(std::filesystem::path dir, config cfg = {});
  ~logger();
  logger(const logger&) = delete;
  logger& operator=(const logger&) = delete;
  logger(logger&&) = delete;
  logger& operator=(logger&&) = delete;

  // Записывает мутацию record в журнал, затем применяет её в памяти.
  // Возвращает прежнее значение, если метка была жива.
  std::optional<value_t> record(label_t label, value_t value);
  // Читает живую метку (из кэша ОЗУ или, если вытеснена, с диска).
  std::optional<value_t> read(const label_t& label) const;
  // Пишет tombstone в журнал, затем удаляет метку из памяти.
  // Возвращает прежнее значение, если метка была жива.
  std::optional<value_t> erase(const label_t& label);

  std::size_t size() const;
  std::size_t journal_size() const;

  class iterator;
  class label_range;

  iterator begin() const;
  iterator end() const;
  // S = 1: диапазон [from, to); пуст, если to <= from.
  label_range view(const label_t& from, const label_t& to) const;
  label_range view() const;

  // Записывает полную сводку в summary.bin (temp -> fsync -> rename) и
  // обрезает журнал до его заголовка.
  void summary();
  // T = 2: только явное уплотнение. Переписывает журнал: по одной записи на
  // живую метку плюс tombstones для меток, ещё присутствующих в summary.bin.
  void compact();

  // Диагностические / тестовые аксессоры (см. README).
  bool is_cached(label_t label) const;
  std::size_t cached_count() const;
  std::size_t sync_count() const noexcept;

 private:
  struct location {
    enum class source : std::uint8_t { journal, summary };
    source where = source::journal;
    std::uint64_t offset = 0;
  };

  struct cache_entry {
    value_t value;
    bool referenced = true;
    std::list<label_t>::iterator clock_pos;
  };

  friend class iterator;
  friend class label_range;

  value_t load_value(label_t label) const;
  value_t read_location(const location& loc) const;
  void cache_insert(label_t label, value_t value) const;
  void cache_remove(label_t label) const;
  void enforce_ram_limit() const;
  void evict_one() const;
  void finish_append();
  void ensure_usable() const;
  std::shared_ptr<const std::vector<label_t>> snapshot() const;
  std::shared_ptr<const std::vector<label_t>> snapshot_range(label_t from, label_t to) const;

  std::filesystem::path dir_;
  config cfg_;
  std::unique_ptr<journal> journal_;
  std::map<label_t, location> index_;
  mutable std::map<label_t, cache_entry> cache_;
  mutable std::list<label_t> clock_;
  mutable std::list<label_t>::iterator hand_ = clock_.end();
  mutable std::size_t cache_bytes_ = 0;
  std::size_t unsynced_ = 0;
  std::set<label_t> summary_labels_;
  bool poisoned_ = false;
};

// Входной итератор по снимку множества меток, зафиксированному при создании (C5):
// набор посещаемых меток фиксирован; значение читается при разыменовании
// итератора. Метки, стёртые до того, как итератор до них дошёл,
// пропускаются автоматически; добавленные позже метки не посещаются.
class logger::iterator {
 public:
  using value_type = logger::value_type;
  using difference_type = std::ptrdiff_t;
  using iterator_category = std::input_iterator_tag;
  using pointer = void;
  using reference = value_type;

  iterator() = default;

  value_type operator*() const;
  iterator& operator++();
  iterator operator++(int);
  bool operator==(const iterator& other) const;
  bool operator!=(const iterator& other) const { return !(*this == other); }

 private:
  friend class logger;
  friend class label_range;

  iterator(const logger* owner, std::shared_ptr<const std::vector<label_t>> labels,
           std::size_t pos);
  void skip_gone();

  const logger* owner_ = nullptr;
  std::shared_ptr<const std::vector<label_t>> labels_;
  std::size_t pos_ = 0;
};

class logger::label_range {
 public:
  iterator begin() const;
  iterator end() const;

 private:
  friend class logger;
  label_range(const logger* owner, std::shared_ptr<const std::vector<label_t>> labels);

  const logger* owner_ = nullptr;
  std::shared_ptr<const std::vector<label_t>> labels_;
};

}  // namespace lablog
