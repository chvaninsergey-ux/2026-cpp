#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "lablog/error.hpp"

namespace lablog::format {

// Byte-level format of variant 8: K = 1 (u64 label, string value),
// C = 0 (CRC32), R = 3 ([u32 len][payload][u32 crc] + zero padding to 8 bytes).

constexpr std::size_t header_size = 16;
constexpr std::uint32_t current_version = 1;
constexpr std::size_t alignment = 8;
constexpr std::size_t max_payload_size = 16 * 1024 * 1024;

enum class opcode : std::uint8_t {
  record = 0x01,
  erase = 0x02,
};

struct payload {
  opcode op = opcode::record;
  std::uint64_t label = 0;
  std::string value;  // ignored for erase
};

enum class record_status {
  ok,
  incomplete,  // fewer bytes than the record needs: torn tail
  bad_crc,     // full record present, checksum mismatch
};

struct record_info {
  record_status status = record_status::incomplete;
  std::size_t total_size = 0;  // record size including length, CRC and padding
  std::size_t payload_size = 0;
  std::uint32_t stored_crc = 0;
  std::uint32_t computed_crc = 0;
};

// 16-byte file header: "LABL", u32 version = 1, 8 reserved zero bytes.
std::array<std::uint8_t, header_size> make_header();

// True when [data, data + size) is a strict prefix of a valid header
// (used to finish a header write torn by a crash).
bool is_header_prefix(const std::uint8_t* data, std::size_t size);

// Validates a complete 16-byte header. Throws corrupt_error (bad magic,
// reserved bytes) or unknown_version (unsupported version).
void validate_header(const std::uint8_t* data, std::size_t size, std::uint64_t file_offset);

std::vector<std::uint8_t> encode_payload(const payload& p);
std::vector<std::uint8_t> encode_record(const payload& p);

// Inspects a record starting at data[0]. Does not throw for a torn or
// CRC-damaged record; throws corrupt_error when the declared payload
// length exceeds max_payload_size (clearly not a torn write).
record_info inspect_record(const std::uint8_t* data, std::size_t available,
                           std::uint64_t file_offset);

payload decode_payload(const std::uint8_t* data, std::size_t size, std::uint64_t file_offset);

// Complete record decode for random access; throws corrupt_error on any damage.
payload decode_record(const std::uint8_t* data, std::size_t available, std::uint64_t file_offset);

}  // namespace lablog::format
