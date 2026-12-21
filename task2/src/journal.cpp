#include "lablog/journal.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <vector>

#include "lablog/error.hpp"
#include "posix.hpp"

namespace lablog {
namespace {

std::uint32_t read_u32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::size_t padding_for(std::size_t unpadded_size) {
  return (format::alignment - (unpadded_size % format::alignment)) % format::alignment;
}

// Сканирует [data, data + size), начинающийся по file_offset в файле `file`,
// собирая валидные записи до первой неполной или повреждённой по CRC записи.
std::vector<journal::located> scan_buffer(const std::vector<std::uint8_t>& data,
                                          std::uint64_t file_offset, std::size_t* consumed_out) {
  std::vector<journal::located> out;
  std::size_t pos = 0;
  while (pos < data.size()) {
    const format::record_info info =
        format::inspect_record(data.data() + pos, data.size() - pos, file_offset + pos);
    if (info.status != format::record_status::ok) {
      break;
    }
    format::payload payload =
        format::decode_payload(data.data() + pos + 4, info.payload_size, file_offset + pos + 4);
    out.push_back(journal::located{file_offset + pos, std::move(payload)});
    pos += info.total_size;
  }
  if (consumed_out != nullptr) {
    *consumed_out = pos;
  }
  return out;
}

void write_header(int fd, std::uint64_t offset) {
  const auto header = format::make_header();
  detail::write_all_at(fd, header.data(), header.size(), offset);
}

// Читает заголовок существующего файла и проверяет его.
void validate_file_header(int fd, std::uint64_t file_size, std::uint64_t file_offset) {
  std::array<std::uint8_t, format::header_size> header{};
  if (file_size < format::header_size) {
    throw corrupt_error("truncated file header", file_offset);
  }
  detail::read_exact_at(fd, header.data(), header.size(), file_offset);
  format::validate_header(header.data(), header.size(), file_offset);
}

std::vector<std::uint8_t> read_tail(int fd, std::uint64_t header_offset, std::uint64_t file_size) {
  const std::uint64_t payload_bytes = file_size > header_offset ? file_size - header_offset : 0;
  std::vector<std::uint8_t> data(static_cast<std::size_t>(payload_bytes));
  if (!data.empty()) {
    detail::read_exact_at(fd, data.data(), data.size(), header_offset);
  }
  return data;
}

}  // namespace

journal::journal(std::filesystem::path path) : path_(std::move(path)) {
  int raw = ::open(path_.c_str(), O_RDWR | O_CLOEXEC);
  if (raw < 0 && errno != ENOENT) {
    detail::throw_io("cannot open journal " + path_.string(), errno);
  }
  if (raw < 0) {
    // Новый журнал: создать его и зафиксировать заголовок до сообщения об успехе.
    detail::fd_guard created(detail::open_file(path_, O_RDWR | O_CREAT | O_EXCL, 0644));
    write_header(created.get(), 0);
    detail::fsync_fd(created.get());
    detail::fsync_directory(path_.parent_path());
    fd_ = std::move(created);
    end_ = format::header_size;
    return;
  }
  fd_.reset(raw);
  const std::uint64_t file_size = detail::fd_size(fd_.get());
  if (file_size == 0) {
    // Особый случай: пустой файл журнала трактуется как журнал без
    // заголовка; заголовок дописывается на место и фиксируется.
    write_header(fd_.get(), 0);
    detail::fsync_fd(fd_.get());
    end_ = format::header_size;
    return;
  }
  if (file_size < format::header_size) {
    std::vector<std::uint8_t> prefix(static_cast<std::size_t>(file_size));
    detail::read_exact_at(fd_.get(), prefix.data(), prefix.size(), 0);
    if (!format::is_header_prefix(prefix.data(), prefix.size())) {
      throw corrupt_error("truncated journal header", file_size);
    }
    // Запись заголовка была оборвана крахом: дописываем его.
    detail::truncate_fd(fd_.get(), 0);
    write_header(fd_.get(), 0);
    detail::fsync_fd(fd_.get());
    end_ = format::header_size;
    return;
  }
  validate_file_header(fd_.get(), file_size, 0);
  end_ = file_size;
}

std::uint64_t journal::size() const { return detail::fd_size(fd_.get()); }

std::uint64_t journal::append(const format::payload& p, fault_action& fault) {
  const std::vector<std::uint8_t> bytes = format::encode_record(p);
  const std::uint64_t offset = end_;
  std::size_t to_write = bytes.size();
  bool short_write = false;
  if (fault.type == fault_action::kind::short_write) {
    to_write = std::min(bytes.size(), fault.max_bytes);
    short_write = true;
    fault = {};
  }
  try {
    detail::write_all_at(fd_.get(), bytes.data(), to_write, offset);
    end_ = offset + static_cast<std::uint64_t>(to_write);
  } catch (...) {
    // Держим end_offset() в соответствии с тем, что реально попало в файл.
    end_ = detail::fd_size(fd_.get());
    fault = {};
    throw;
  }
  if (short_write) {
    throw io_error("injected short journal write", EIO);
  }
  if (fault.type == fault_action::kind::before_fsync) {
    fault = {};
    throw io_error("injected failure before fsync", EIO);
  }
  if (fault.type == fault_action::kind::after_fsync) {
    fault = {};
    sync();
    throw io_error("injected failure after fsync", EIO);
  }
  return offset;
}

void journal::sync() {
  detail::fsync_fd(fd_.get());
  ++sync_count_;
}

void journal::truncate_to(std::uint64_t offset) {
  detail::truncate_fd(fd_.get(), offset);
  detail::fsync_fd(fd_.get());
  end_ = offset;
}

void journal::rewrite(const std::vector<std::uint8_t>& bytes) {
  detail::write_file_atomic(path_, bytes.data(), bytes.size());
  detail::fd_guard reopened(detail::open_file(path_, O_RDWR));
  fd_ = std::move(reopened);
  end_ = bytes.size();
}

format::payload journal::read_at(std::uint64_t offset) const {
  std::array<std::uint8_t, 4> len_bytes{};
  detail::read_exact_at(fd_.get(), len_bytes.data(), len_bytes.size(), offset);
  const std::uint32_t payload_size = read_u32(len_bytes.data());
  if (payload_size > format::max_payload_size) {
    throw corrupt_error("record length exceeds limit", offset);
  }
  const std::size_t unpadded = 4 + static_cast<std::size_t>(payload_size) + 4;
  const std::size_t total = unpadded + padding_for(unpadded);
  std::vector<std::uint8_t> bytes(total);
  detail::read_exact_at(fd_.get(), bytes.data(), bytes.size(), offset);
  return format::decode_record(bytes.data(), bytes.size(), offset);
}

std::vector<journal::located> journal::recover() {
  const std::uint64_t total = detail::fd_size(fd_.get());
  if (total < format::header_size) {
    throw corrupt_error("journal shorter than header", total);
  }
  const std::vector<std::uint8_t> data = read_tail(fd_.get(), format::header_size, total);
  std::size_t consumed = 0;
  std::vector<located> records = scan_buffer(data, format::header_size, &consumed);
  const std::uint64_t valid_end = format::header_size + static_cast<std::uint64_t>(consumed);
  if (valid_end < total) {
    // Задокументированная граница: неполная запись или полная запись с
    // неверным CRC — оборванный/повреждённый хвост; сохраняем валидный префикс и обрезаем
    // остальное.
    truncate_to(valid_end);
  }
  return records;
}

std::vector<journal::located> scan_file(const std::filesystem::path& path) {
  detail::fd_guard fd = detail::open_file(path, O_RDONLY);
  const std::uint64_t total = detail::fd_size(fd.get());
  validate_file_header(fd.get(), total, 0);
  const std::vector<std::uint8_t> data = read_tail(fd.get(), format::header_size, total);
  return scan_buffer(data, format::header_size, nullptr);
}

format::payload read_record_from_file(const std::filesystem::path& path, std::uint64_t offset) {
  detail::fd_guard fd = detail::open_file(path, O_RDONLY);
  std::array<std::uint8_t, 4> len_bytes{};
  detail::read_exact_at(fd.get(), len_bytes.data(), len_bytes.size(), offset);
  const std::uint32_t payload_size = read_u32(len_bytes.data());
  if (payload_size > format::max_payload_size) {
    throw corrupt_error("record length exceeds limit", offset);
  }
  const std::size_t unpadded = 4 + static_cast<std::size_t>(payload_size) + 4;
  const std::size_t total = unpadded + padding_for(unpadded);
  std::vector<std::uint8_t> bytes(total);
  detail::read_exact_at(fd.get(), bytes.data(), bytes.size(), offset);
  return format::decode_record(bytes.data(), bytes.size(), offset);
}

}  // namespace lablog
