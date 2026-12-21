#include "lablog/format.hpp"

#include <cstring>

#include "lablog/crc32.hpp"

namespace lablog::format {
namespace {

void append_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
  out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
  out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
  out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
  out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
}

void append_u64(std::vector<std::uint8_t>& out, std::uint64_t v) {
  for (int i = 0; i < 8; ++i) {
    out.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFFu));
  }
}

std::uint32_t read_u32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint64_t read_u64(const std::uint8_t* p) {
  std::uint64_t v = 0;
  for (int i = 0; i < 8; ++i) {
    v |= static_cast<std::uint64_t>(p[i]) << (8 * i);
  }
  return v;
}

std::size_t padding_for(std::size_t unpadded_size) {
  return (alignment - (unpadded_size % alignment)) % alignment;
}

}  // namespace

std::array<std::uint8_t, header_size> make_header() {
  std::array<std::uint8_t, header_size> h{};
  h[0] = 'L';
  h[1] = 'A';
  h[2] = 'B';
  h[3] = 'L';
  h[4] = static_cast<std::uint8_t>(current_version & 0xFFu);
  h[5] = static_cast<std::uint8_t>((current_version >> 8) & 0xFFu);
  h[6] = static_cast<std::uint8_t>((current_version >> 16) & 0xFFu);
  h[7] = static_cast<std::uint8_t>((current_version >> 24) & 0xFFu);
  return h;
}

bool is_header_prefix(const std::uint8_t* data, std::size_t size) {
  if (size > header_size) {
    return false;
  }
  const auto h = make_header();
  return std::memcmp(data, h.data(), size) == 0;
}

void validate_header(const std::uint8_t* data, std::size_t size, std::uint64_t file_offset) {
  if (size < header_size) {
    throw corrupt_error("truncated file header", file_offset);
  }
  if (std::memcmp(data, "LABL", 4) != 0) {
    throw corrupt_error("bad file magic", file_offset);
  }
  const std::uint32_t version = read_u32(data + 4);
  if (version != current_version) {
    throw unknown_version(version, file_offset + 4);
  }
  for (std::size_t i = 8; i < header_size; ++i) {
    if (data[i] != 0) {
      throw corrupt_error("non-zero reserved header byte", file_offset + i);
    }
  }
}

std::vector<std::uint8_t> encode_payload(const payload& p) {
  std::vector<std::uint8_t> out;
  out.push_back(static_cast<std::uint8_t>(p.op));
  append_u64(out, p.label);
  if (p.op == opcode::record) {
    if (p.value.size() > max_payload_size) {
      throw error("value is too large for the journal format");
    }
    append_u32(out, static_cast<std::uint32_t>(p.value.size()));
    out.insert(out.end(), p.value.begin(), p.value.end());
  }
  return out;
}

std::vector<std::uint8_t> encode_record(const payload& p) {
  const std::vector<std::uint8_t> body = encode_payload(p);
  const std::uint32_t crc = crc32(body.data(), body.size());
  const std::size_t unpadded = 4 + body.size() + 4;
  std::vector<std::uint8_t> out;
  out.reserve(unpadded + padding_for(unpadded));
  append_u32(out, static_cast<std::uint32_t>(body.size()));
  out.insert(out.end(), body.begin(), body.end());
  append_u32(out, crc);
  out.resize(unpadded + padding_for(unpadded), 0);
  return out;
}

record_info inspect_record(const std::uint8_t* data, std::size_t available,
                           std::uint64_t file_offset) {
  record_info info;
  if (available < 4) {
    return info;
  }
  const std::uint32_t payload_size = read_u32(data);
  if (payload_size > max_payload_size) {
    throw corrupt_error("record length exceeds limit", file_offset);
  }
  info.payload_size = static_cast<std::size_t>(payload_size);
  const std::size_t unpadded = 4 + info.payload_size + 4;
  const std::size_t total = unpadded + padding_for(unpadded);
  if (available < total) {
    return info;
  }
  info.total_size = total;
  info.stored_crc = read_u32(data + 4 + info.payload_size);
  info.computed_crc = crc32(data + 4, info.payload_size);
  info.status = info.stored_crc == info.computed_crc ? record_status::ok : record_status::bad_crc;
  return info;
}

payload decode_payload(const std::uint8_t* data, std::size_t size, std::uint64_t file_offset) {
  if (size < 1) {
    throw corrupt_error("empty record payload", file_offset);
  }
  payload p;
  const auto raw_op = data[0];
  if (raw_op == static_cast<std::uint8_t>(opcode::record)) {
    p.op = opcode::record;
  } else if (raw_op == static_cast<std::uint8_t>(opcode::erase)) {
    p.op = opcode::erase;
  } else {
    throw corrupt_error("unknown operation code", file_offset);
  }
  if (size < 9) {
    throw corrupt_error("truncated label in payload", file_offset);
  }
  p.label = read_u64(data + 1);
  if (p.op == opcode::erase) {
    if (size != 9) {
      throw corrupt_error("unexpected bytes in erase payload", file_offset);
    }
    return p;
  }
  if (size < 13) {
    throw corrupt_error("truncated value length in payload", file_offset);
  }
  const std::uint32_t value_size = read_u32(data + 9);
  if (static_cast<std::size_t>(value_size) != size - 13) {
    throw corrupt_error("value length does not match payload size", file_offset);
  }
  p.value.assign(reinterpret_cast<const char*>(data + 13), value_size);
  return p;
}

payload decode_record(const std::uint8_t* data, std::size_t available, std::uint64_t file_offset) {
  const record_info info = inspect_record(data, available, file_offset);
  if (info.status != record_status::ok) {
    throw corrupt_error("damaged record", file_offset);
  }
  return decode_payload(data + 4, info.payload_size, file_offset + 4);
}

}  // namespace lablog::format
