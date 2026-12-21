#include "lablog/error.hpp"

#include <cstring>

namespace lablog {

error::error(const std::string& what_arg) : std::runtime_error(what_arg) {}

io_error::io_error(const std::string& what_arg, int errno_code)
    : error(what_arg + ": " + std::strerror(errno_code)), errno_code_(errno_code) {}

corrupt_error::corrupt_error(const std::string& what_arg, std::uint64_t offset)
    : error(what_arg + " at offset " + std::to_string(offset)), offset_(offset) {}

unknown_version::unknown_version(std::uint32_t version, std::uint64_t offset)
    : corrupt_error("unknown format version " + std::to_string(version), offset),
      version_(version) {}

}  // namespace lablog
