#include "detail.hpp"

#include <bit>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

namespace wavebench {

namespace {

constexpr std::uint32_t kFrameVersion = 1;
constexpr std::size_t kHeaderSize = 20;

void append_u32(std::vector<unsigned char>& out, std::uint32_t value) {
  out.push_back(static_cast<unsigned char>(value & 0xFFu));
  out.push_back(static_cast<unsigned char>((value >> 8) & 0xFFu));
  out.push_back(static_cast<unsigned char>((value >> 16) & 0xFFu));
  out.push_back(static_cast<unsigned char>((value >> 24) & 0xFFu));
}

std::uint32_t read_u32(const std::vector<unsigned char>& in, std::size_t off) {
  return static_cast<std::uint32_t>(in[off]) |
         (static_cast<std::uint32_t>(in[off + 1]) << 8) |
         (static_cast<std::uint32_t>(in[off + 2]) << 16) |
         (static_cast<std::uint32_t>(in[off + 3]) << 24);
}

} // namespace

namespace detail {

void write_frame_file(const std::filesystem::path& file, std::uint32_t width,
                      std::uint32_t height, std::uint32_t step,
                      const std::vector<double>& data) {
  const std::size_t expected =
      static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  if (data.size() != expected) {
    throw error("frame data size does not match width*height");
  }
  std::vector<unsigned char> bytes;
  bytes.reserve(kHeaderSize + expected * 8);
  bytes.push_back('W');
  bytes.push_back('B');
  bytes.push_back('C');
  bytes.push_back('H');
  append_u32(bytes, kFrameVersion);
  append_u32(bytes, width);
  append_u32(bytes, height);
  append_u32(bytes, step);
  for (double value : data) {
    const std::uint64_t bits = std::bit_cast<std::uint64_t>(value);
    for (int shift = 0; shift < 64; shift += 8) {
      bytes.push_back(static_cast<unsigned char>((bits >> shift) & 0xFFu));
    }
  }
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  if (!out) {
    throw error("cannot open frame file for writing: " + file.string());
  }
  out.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
  if (!out) {
    throw error("failed to write frame file: " + file.string());
  }
}

} // namespace detail

frame read_frame(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) {
    throw error("cannot open frame file for reading: " + file.string());
  }
  std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
  if (bytes.size() < kHeaderSize) {
    throw error("frame file is truncated (header)");
  }
  if (bytes[0] != 'W' || bytes[1] != 'B' || bytes[2] != 'C' ||
      bytes[3] != 'H') {
    throw error("bad frame magic");
  }
  const std::uint32_t version = read_u32(bytes, 4);
  if (version != kFrameVersion) {
    throw error("unsupported frame version: " + std::to_string(version));
  }
  frame result;
  result.width = read_u32(bytes, 8);
  result.height = read_u32(bytes, 12);
  result.step = read_u32(bytes, 16);
  if (result.width == 0 || result.height == 0) {
    throw error("frame dimensions must be non-zero");
  }
  const std::size_t cells = static_cast<std::size_t>(result.width) *
                            static_cast<std::size_t>(result.height);
  if (cells > (std::numeric_limits<std::size_t>::max() - kHeaderSize) / 8) {
    throw error("frame dimensions overflow");
  }
  const std::size_t expected = kHeaderSize + cells * 8;
  if (bytes.size() != expected) {
    throw error("frame file has wrong size");
  }
  result.data.resize(cells);
  for (std::size_t k = 0; k < cells; ++k) {
    std::uint64_t bits = 0;
    const std::size_t off = kHeaderSize + k * 8;
    for (int shift = 0; shift < 64; shift += 8) {
      bits |= static_cast<std::uint64_t>(bytes[off + shift / 8]) << shift;
    }
    result.data[k] = std::bit_cast<double>(bits);
  }
  return result;
}

} // namespace wavebench
