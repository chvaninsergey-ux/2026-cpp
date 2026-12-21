#include "lablog/logger.hpp"

#include <cerrno>
#include <system_error>

#include "posix.hpp"

namespace lablog {
namespace {

constexpr std::size_t kCacheEntryOverhead = 32;

}  // namespace

logger::logger(std::filesystem::path dir, config cfg) : dir_(std::move(dir)), cfg_(std::move(cfg)) {
  if (cfg_.fsync_batch == 0) {
    cfg_.fsync_batch = 1;
  }
  std::error_code ec;
  std::filesystem::create_directories(dir_, ec);
  if (ec) {
    throw io_error("cannot create directory " + dir_.string(), ec.value());
  }
  if (!std::filesystem::is_directory(dir_)) {
    throw io_error("not a directory: " + dir_.string(), ENOTDIR);
  }

  // 1. Восстановление из сводки, если она существует.
  std::error_code exists_ec;
  if (std::filesystem::exists(dir_ / "summary.bin", exists_ec)) {
    const auto records = scan_file(dir_ / "summary.bin");
    for (const auto& rec : records) {
      if (rec.data.op == format::opcode::record) {
        index_[rec.data.label] = location{location::source::summary, rec.offset};
        summary_labels_.insert(rec.data.label);
      } else {
        index_.erase(rec.data.label);
        summary_labels_.erase(rec.data.label);
      }
    }
  }

  // 2. Создать/открыть журнал и проиграть его в порядке файла (C4).
  journal_ = std::make_unique<journal>(dir_ / "journal.bin");
  const auto records = journal_->recover();
  for (const auto& rec : records) {
    if (rec.data.op == format::opcode::record) {
      index_[rec.data.label] = location{location::source::journal, rec.offset};
    } else {
      index_.erase(rec.data.label);
    }
  }
}

logger::~logger() {
  if (journal_) {
    try {
      journal_->sync();
    } catch (...) {
      // Деструктор не должен бросать исключения; отложенные операции уже
      // подтверждены согласно политике F.
    }
  }
}

void logger::ensure_usable() const {
  if (poisoned_) {
    throw io_error("logger is unusable after a failed journal write", EIO);
  }
}

void logger::finish_append() {
  ++unsynced_;
  if (unsynced_ >= cfg_.fsync_batch) {
    try {
      journal_->sync();
    } catch (...) {
      poisoned_ = true;
      throw;
    }
    unsynced_ = 0;
  }
}

logger::value_t logger::read_location(const location& loc) const {
  format::payload p = loc.where == location::source::journal
                          ? journal_->read_at(loc.offset)
                          : read_record_from_file(dir_ / "summary.bin", loc.offset);
  if (p.op != format::opcode::record) {
    throw corrupt_error("expected a record payload at stored location", loc.offset);
  }
  return p.value;
}

logger::value_t logger::load_value(label_t label) const {
  auto cit = cache_.find(label);
  if (cit != cache_.end()) {
    cit->second.referenced = true;
    return cit->second.value;
  }
  const auto iit = index_.find(label);
  if (iit == index_.end()) {
    throw error("internal: value requested for a non-live label");
  }
  value_t value = read_location(iit->second);
  cache_insert(label, value);
  enforce_ram_limit();
  return value;
}

void logger::cache_insert(label_t label, value_t value) const {
  auto it = cache_.find(label);
  if (it != cache_.end()) {
    cache_bytes_ -= it->second.value.size() + kCacheEntryOverhead;
    it->second.value = std::move(value);
    it->second.referenced = true;
    cache_bytes_ += it->second.value.size() + kCacheEntryOverhead;
    return;
  }
  clock_.push_back(label);
  auto pos = std::prev(clock_.end());
  const auto [ins, inserted] = cache_.emplace(label, cache_entry{std::move(value), true, pos});
  (void)inserted;
  cache_bytes_ += ins->second.value.size() + kCacheEntryOverhead;
}

void logger::cache_remove(label_t label) const {
  auto it = cache_.find(label);
  if (it == cache_.end()) {
    return;
  }
  cache_bytes_ -= it->second.value.size() + kCacheEntryOverhead;
  const auto pos = it->second.clock_pos;
  if (hand_ == pos) {
    ++hand_;
  }
  clock_.erase(pos);
  cache_.erase(it);
}

void logger::evict_one() const {
  if (clock_.empty()) {
    return;
  }
  if (hand_ == clock_.end()) {
    hand_ = clock_.begin();
  }
  for (;;) {
    auto it = cache_.find(*hand_);
    if (it == cache_.end()) {
      // Защитная проверка: кэш и список CLOCK должны оставаться согласованными.
      hand_ = clock_.erase(hand_);
      if (clock_.empty()) {
        hand_ = clock_.end();
        return;
      }
      if (hand_ == clock_.end()) {
        hand_ = clock_.begin();
      }
      continue;
    }
    if (!it->second.referenced) {
      cache_bytes_ -= it->second.value.size() + kCacheEntryOverhead;
      cache_.erase(it);
      hand_ = clock_.erase(hand_);
      if (hand_ == clock_.end()) {
        hand_ = clock_.begin();
      }
      return;
    }
    it->second.referenced = false;
    ++hand_;
    if (hand_ == clock_.end()) {
      hand_ = clock_.begin();
    }
  }
}

void logger::enforce_ram_limit() const {
  while (cache_bytes_ > cfg_.ram_limit && !clock_.empty()) {
    evict_one();
  }
}

std::optional<logger::value_t> logger::record(label_t label, value_t value) {
  ensure_usable();

  std::optional<value_t> previous;
  if (index_.find(label) != index_.end()) {
    previous = load_value(label);
  }

  format::payload p;
  p.op = format::opcode::record;
  p.label = label;
  p.value = std::move(value);

  std::uint64_t offset = 0;
  try {
    offset = journal_->append(p, cfg_.fault);
  } catch (const io_error&) {
    poisoned_ = true;
    throw;
  }
  finish_append();

  index_[label] = location{location::source::journal, offset};
  cache_insert(label, std::move(p.value));
  enforce_ram_limit();
  return previous;
}

std::optional<logger::value_t> logger::read(const label_t& label) const {
  if (index_.find(label) == index_.end()) {
    return std::nullopt;
  }
  return load_value(label);
}

std::optional<logger::value_t> logger::erase(const label_t& label) {
  ensure_usable();

  std::optional<value_t> previous;
  if (index_.find(label) != index_.end()) {
    previous = load_value(label);
  }

  format::payload p;
  p.op = format::opcode::erase;
  p.label = label;

  try {
    (void)journal_->append(p, cfg_.fault);
  } catch (const io_error&) {
    poisoned_ = true;
    throw;
  }
  finish_append();

  index_.erase(label);
  cache_remove(label);
  return previous;
}

std::size_t logger::size() const { return index_.size(); }

std::size_t logger::journal_size() const { return static_cast<std::size_t>(journal_->size()); }

void logger::summary() {
  ensure_usable();

  const auto header = format::make_header();
  std::vector<std::uint8_t> bytes(header.begin(), header.end());
  std::map<label_t, location> new_locations;

  for (const auto& [label, loc] : index_) {
    const value_t value = load_value(label);
    format::payload p;
    p.op = format::opcode::record;
    p.label = label;
    p.value = value;
    new_locations[label] = location{location::source::summary, bytes.size()};
    const std::vector<std::uint8_t> rec = format::encode_record(p);
    bytes.insert(bytes.end(), rec.begin(), rec.end());
  }

  detail::write_file_atomic(dir_ / "summary.bin", bytes.data(), bytes.size());

  for (auto& [label, loc] : index_) {
    loc = new_locations.at(label);
  }
  summary_labels_.clear();
  for (const auto& [label, loc] : index_) {
    summary_labels_.insert(label);
  }
  // После успешной сводки журнал обрезается до заголовка.
  journal_->truncate_to(format::header_size);
  unsynced_ = 0;
}

void logger::compact() {
  ensure_usable();

  const auto header = format::make_header();
  std::vector<std::uint8_t> bytes(header.begin(), header.end());
  std::map<label_t, location> new_locations;

  for (const auto& [label, loc] : index_) {
    const value_t value = load_value(label);
    format::payload p;
    p.op = format::opcode::record;
    p.label = label;
    p.value = value;
    new_locations[label] = location{location::source::journal, bytes.size()};
    const std::vector<std::uint8_t> rec = format::encode_record(p);
    bytes.insert(bytes.end(), rec.begin(), rec.end());
  }
  // Tombstone'ы должны пережить уплотнение, пока старый summary.bin ещё
  // содержит метку; иначе восстановление воскресит её.
  for (const label_t label : summary_labels_) {
    if (index_.find(label) != index_.end()) {
      continue;
    }
    format::payload p;
    p.op = format::opcode::erase;
    p.label = label;
    const std::vector<std::uint8_t> rec = format::encode_record(p);
    bytes.insert(bytes.end(), rec.begin(), rec.end());
  }

  journal_->rewrite(bytes);

  for (auto& [label, loc] : index_) {
    loc = new_locations.at(label);
  }
  unsynced_ = 0;
}

bool logger::is_cached(label_t label) const { return cache_.find(label) != cache_.end(); }

std::size_t logger::cached_count() const { return cache_.size(); }

std::size_t logger::sync_count() const noexcept { return journal_ ? journal_->sync_count() : 0; }

std::shared_ptr<const std::vector<logger::label_t>> logger::snapshot() const {
  auto labels = std::make_shared<std::vector<label_t>>();
  labels->reserve(index_.size());
  for (const auto& entry : index_) {
    labels->push_back(entry.first);
  }
  return labels;
}

std::shared_ptr<const std::vector<logger::label_t>> logger::snapshot_range(label_t from,
                                                                           label_t to) const {
  auto labels = std::make_shared<std::vector<label_t>>();
  if (to <= from) {
    return labels;
  }
  for (auto it = index_.lower_bound(from); it != index_.end() && it->first < to; ++it) {
    labels->push_back(it->first);
  }
  return labels;
}

logger::label_range logger::view() const { return label_range(this, snapshot()); }

logger::label_range logger::view(const label_t& from, const label_t& to) const {
  return label_range(this, snapshot_range(from, to));
}

logger::iterator logger::begin() const {
  auto labels = snapshot();
  return iterator(this, std::move(labels), 0);
}

logger::iterator logger::end() const {
  auto labels = snapshot();
  const std::size_t n = labels->size();
  return iterator(this, std::move(labels), n);
}

logger::iterator::iterator(const logger* owner, std::shared_ptr<const std::vector<label_t>> labels,
                           std::size_t pos)
    : owner_(owner), labels_(std::move(labels)), pos_(pos) {
  skip_gone();
}

void logger::iterator::skip_gone() {
  if (owner_ == nullptr || !labels_) {
    return;
  }
  while (pos_ < labels_->size() && owner_->index_.find((*labels_)[pos_]) == owner_->index_.end()) {
    ++pos_;
  }
}

logger::iterator::value_type logger::iterator::operator*() const {
  if (owner_ == nullptr || !labels_ || pos_ >= labels_->size()) {
    throw error("dereference of end iterator");
  }
  const label_t label = (*labels_)[pos_];
  const std::optional<value_t> value = owner_->read(label);
  if (!value) {
    throw error("dereference of iterator to an erased label");
  }
  return value_type{label, *value};
}

logger::iterator& logger::iterator::operator++() {
  if (pos_ < labels_->size()) {
    ++pos_;
  }
  skip_gone();
  return *this;
}

logger::iterator logger::iterator::operator++(int) {
  iterator copy = *this;
  ++(*this);
  return copy;
}

bool logger::iterator::operator==(const iterator& other) const {
  return owner_ == other.owner_ && pos_ == other.pos_;
}

logger::label_range::label_range(const logger* owner,
                                 std::shared_ptr<const std::vector<label_t>> labels)
    : owner_(owner), labels_(std::move(labels)) {}

logger::iterator logger::label_range::begin() const { return iterator(owner_, labels_, 0); }

logger::iterator logger::label_range::end() const {
  const std::size_t n = labels_ ? labels_->size() : 0;
  return iterator(owner_, labels_, n);
}

}  // namespace lablog
