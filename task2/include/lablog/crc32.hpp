#pragma once

#include <cstddef>
#include <cstdint>

namespace lablog {

// CRC-32 (отражённый полином 0xEDB88320, init 0xFFFFFFFF, финальный XOR
// 0xFFFFFFFF) — вариант контрольной суммы C = 0 задания.
std::uint32_t crc32(const std::uint8_t* data, std::size_t size) noexcept;

}  // namespace lablog
