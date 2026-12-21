#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "lablog/detail/fd_guard.hpp"
#include "lablog/format.hpp"

namespace lablog {

// One-shot failure injection hook used by crash tests (§6.3).
struct fault_action {
  enum class kind {
    none,
    short_write,   // write only max_bytes of the record, then throw io_error
    before_fsync,  // write whole record, throw io_error before any fsync
    after_fsync,   // write record, fsync it, then throw io_error
  };

  kind type = kind::none;
  std::size_t max_bytes = 0;
};

// Single journal file (journal.bin). Owns the descriptor; all I/O errors are
// reported as io_error, format damage as corrupt_error.
class journal {
 public:
  explicit journal(std::filesystem::path path);
  ~journal() = default;
  journal(const journal&) = delete;
  journal& operator=(const journal&) = delete;
  journal(journal&&) = delete;
  journal& operator=(journal&&) = delete;

  const std::filesystem::path& path() const noexcept { return path_; }

  // Current file size in bytes (header included).
  std::uint64_t size() const;
  // Offset at which the next record will be appended.
  std::uint64_t end_offset() const noexcept { return end_; }

  // Appends one record at end_offset(). Consumes the one-shot fault hook if
  // set. Returns the record's starting offset. Throws io_error on failure,
  // leaving any partially written bytes in the file for recovery to trim.
  std::uint64_t append(const format::payload& p, fault_action& fault);

  // fsyncs the journal file; sync_count() counts these calls.
  void sync();
  std::size_t sync_count() const noexcept { return sync_count_; }

  // Truncates the file to offset and fsyncs it.
  void truncate_to(std::uint64_t offset);

  // Atomically replaces the journal contents (temp file -> fsync -> rename ->
  // fsync dir) and reopens the descriptor.
  void rewrite(const std::vector<std::uint8_t>& bytes);

  // Reads and verifies one record at offset (for values evicted from RAM).
  format::payload read_at(std::uint64_t offset) const;

  struct located {
    std::uint64_t offset;
    format::payload data;
  };

  // Validates the header, replays records in file order and truncates a torn
  // or CRC-damaged tail to the last valid record boundary.
  std::vector<located> recover();

 private:
  std::filesystem::path path_;
  detail::fd_guard fd_;
  std::uint64_t end_ = 0;
  std::size_t sync_count_ = 0;
};

// Scans an existing snapshot file (summary.bin) with the same record format.
// A damaged/torn tail is ignored (valid prefix returned); a bad header throws.
std::vector<journal::located> scan_file(const std::filesystem::path& path);

// Reads and verifies one record at offset from an arbitrary file.
format::payload read_record_from_file(const std::filesystem::path& path, std::uint64_t offset);

}  // namespace lablog
