#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

#include "lablog/detail/fd_guard.hpp"

namespace lablog::detail {

[[noreturn]] void throw_io(const std::string& what, int err);

// Opens a file or throws io_error.
fd_guard open_file(const std::filesystem::path& path, int flags, int mode = 0644);

void write_all_at(int fd, const std::uint8_t* data, std::size_t size, std::uint64_t offset);
void read_exact_at(int fd, std::uint8_t* dst, std::size_t size, std::uint64_t offset);
void fsync_fd(int fd);
void truncate_fd(int fd, std::uint64_t size);
std::uint64_t fd_size(int fd);
void fsync_directory(const std::filesystem::path& dir);
void rename_path(const std::filesystem::path& from, const std::filesystem::path& to);

// Writes data to temp file in the target's directory, fsyncs it, renames it
// over target and fsyncs the directory.
void write_file_atomic(const std::filesystem::path& target, const std::uint8_t* data,
                       std::size_t size);

}  // namespace lablog::detail
