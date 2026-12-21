#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

namespace lablog {

// Базовый класс всех исключений библиотеки (C8).
class error : public std::runtime_error {
 public:
  explicit error(const std::string& what_arg);
};

// Ошибка диска/файла/ОС; code() хранит значение POSIX errno.
class io_error : public error {
 public:
  io_error(const std::string& what_arg, int errno_code);

  int code() const noexcept { return errno_code_; }

 private:
  int errno_code_;
};

// Данные на диске повреждены; offset() указывает на первый подозрительный байт
// (0 для проблем заголовка файла).
class corrupt_error : public error {
 public:
  corrupt_error(const std::string& what_arg, std::uint64_t offset);

  std::uint64_t offset() const noexcept { return offset_; }

 private:
  std::uint64_t offset_;
};

// Заголовок содержит версию, которую эта сборка не понимает.
class unknown_version : public corrupt_error {
 public:
  unknown_version(std::uint32_t version, std::uint64_t offset);

  std::uint32_t version() const noexcept { return version_; }

 private:
  std::uint32_t version_;
};

}  // namespace lablog
