#pragma once

#include <cstddef>
#include <cstdint>

namespace lablog {

// CRC-32 (reflected polynomial 0xEDB88320, init 0xFFFFFFFF, final XOR
// 0xFFFFFFFF) — checksum variant C = 0 of the task.
std::uint32_t crc32(const std::uint8_t* data, std::size_t size) noexcept;

}  // namespace lablog
