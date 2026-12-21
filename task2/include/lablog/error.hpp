#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

namespace lablog {

// Base class for every error thrown by the library (C8).
class error : public std::runtime_error {
 public:
  explicit error(const std::string& what_arg);
};

// Disk/file/OS level failure; code() carries the POSIX errno value.
class io_error : public error {
 public:
  io_error(const std::string& what_arg, int errno_code);

  int code() const noexcept { return errno_code_; }

 private:
  int errno_code_;
};

// On-disk data is damaged; offset() points to the first suspicious byte
// (0 for file-level header problems).
class corrupt_error : public error {
 public:
  corrupt_error(const std::string& what_arg, std::uint64_t offset);

  std::uint64_t offset() const noexcept { return offset_; }

 private:
  std::uint64_t offset_;
};

// Header carries a version this build does not understand.
class unknown_version : public corrupt_error {
 public:
  unknown_version(std::uint32_t version, std::uint64_t offset);

  std::uint32_t version() const noexcept { return version_; }

 private:
  std::uint32_t version_;
};

}  // namespace lablog
