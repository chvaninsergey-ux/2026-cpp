#pragma once

#include <unistd.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "lablog/logger.hpp"

namespace testutil {

inline std::filesystem::path fresh_dir(const std::string& name) {
  const auto path = std::filesystem::temp_directory_path() /
                    ("lablog_test_" + name + "_" + std::to_string(static_cast<long>(::getpid())));
  std::error_code ec;
  std::filesystem::remove_all(path, ec);
  std::filesystem::create_directories(path);
  return path;
}

class temp_dir {
 public:
  explicit temp_dir(std::string name) : path_(fresh_dir(name)) {}
  ~temp_dir() {
    std::error_code ec;
    std::filesystem::permissions(path_, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::add, ec);
    std::filesystem::remove_all(path_, ec);
  }
  temp_dir(const temp_dir&) = delete;
  temp_dir& operator=(const temp_dir&) = delete;
  const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};

inline lablog::config default_config() {
  lablog::config cfg;
  cfg.ram_limit = 1024 * 1024;
  cfg.fsync_batch = 4;
  return cfg;
}

inline std::vector<std::uint8_t> read_bytes(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),
                                   std::istreambuf_iterator<char>());
}

inline void write_bytes(const std::filesystem::path& p, const std::vector<std::uint8_t>& data) {
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

// Размер одной записи R = 3 со строковым значением длины value_length байт.
inline std::size_t record_size(std::size_t value_length) {
  const std::size_t payload = 1 + 8 + 4 + value_length;
  const std::size_t unpadded = 4 + payload + 4;
  return unpadded + (8 - unpadded % 8) % 8;
}

inline std::vector<lablog::logger::value_type> collect(const lablog::logger& log) {
  std::vector<lablog::logger::value_type> out;
  for (const auto& kv : log) {
    out.push_back(kv);
  }
  return out;
}

}  // namespace testutil
