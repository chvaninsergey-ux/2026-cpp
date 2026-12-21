#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "lablog/error.hpp"

namespace lablog::format {

// Побайтовый формат варианта 8: K = 1 (метка u64, строковое значение),
// C = 0 (CRC32), R = 3 ([u32 len][payload][u32 crc] + нулевой паддинг до 8 байт).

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
  std::string value;  // для erase игнорируется
};

enum class record_status {
  ok,
  incomplete,  // байт меньше, чем нужно записи: оборванный хвост
  bad_crc,     // запись целиком есть, но контрольная сумма не совпала
};

struct record_info {
  record_status status = record_status::incomplete;
  std::size_t total_size = 0;  // размер записи с учётом длины, CRC и паддинга
  std::size_t payload_size = 0;
  std::uint32_t stored_crc = 0;
  std::uint32_t computed_crc = 0;
};

// 16-байтовый заголовок файла: "LABL", u32 версия = 1, 8 зарезервированных нулевых байт.
std::array<std::uint8_t, header_size> make_header();

// Истина, когда [data, data + size) — строгий префикс корректного заголовка
// (используется, чтобы дописать заголовок, оборванный крахом).
bool is_header_prefix(const std::uint8_t* data, std::size_t size);

// Проверяет полный 16-байтовый заголовок. Бросает corrupt_error (неверная магия,
// зарезервированные байты) или unknown_version (неподдерживаемая версия).
void validate_header(const std::uint8_t* data, std::size_t size, std::uint64_t file_offset);

std::vector<std::uint8_t> encode_payload(const payload& p);
std::vector<std::uint8_t> encode_record(const payload& p);

// Проверяет запись, начинающуюся в data[0]. Не бросает исключение для оборванной
// или повреждённой по CRC записи; бросает corrupt_error, если объявленная длина
// payload превышает max_payload_size (это явно не оборванная запись).
record_info inspect_record(const std::uint8_t* data, std::size_t available,
                           std::uint64_t file_offset);

payload decode_payload(const std::uint8_t* data, std::size_t size, std::uint64_t file_offset);

// Полное декодирование записи для произвольного доступа; при любом повреждении бросает
// corrupt_error.
payload decode_record(const std::uint8_t* data, std::size_t available, std::uint64_t file_offset);

}  // namespace lablog::format
