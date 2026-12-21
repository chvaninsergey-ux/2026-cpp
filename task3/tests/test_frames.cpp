#include "common.hpp"
#include "helpers.hpp"
#include "wavebench/wavebench.hpp"

#include <bit>
#include <cstdint>
#include <doctest.h>
#include <filesystem>
#include <fstream>
#include <vector>

using namespace wavebench;
using namespace test_helpers;

namespace {

std::vector<unsigned char> read_bytes(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return std::vector<unsigned char>((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
}

void append_u32(std::vector<unsigned char>& out, std::uint32_t value) {
  out.push_back(static_cast<unsigned char>(value & 0xFFu));
  out.push_back(static_cast<unsigned char>((value >> 8) & 0xFFu));
  out.push_back(static_cast<unsigned char>((value >> 16) & 0xFFu));
  out.push_back(static_cast<unsigned char>((value >> 24) & 0xFFu));
}

} // namespace

TEST_CASE(
    "frames: snapshot round-trip is byte-for-byte and format is WBCH v1") {
  const auto dir = unique_temp_dir("roundtrip");
  const auto file = dir / "manual.bin";

  auto cfg = base_config();
  cfg.grid_w = 24;
  cfg.grid_h = 18;
  cfg.threads = 2;
  cfg.areas = 5;
  cfg.eps_amp = 0.0;

  bench b{cfg};
  b.run(7);
  b.snapshot(file);

  const frame parsed = read_frame(file);
  CHECK(parsed.width == 24);
  CHECK(parsed.height == 18);
  CHECK(parsed.step == 7);
  CHECK(bitwise_equal(parsed.data, b.field()));

  std::vector<unsigned char> expected;
  expected.push_back('W');
  expected.push_back('B');
  expected.push_back('C');
  expected.push_back('H');
  append_u32(expected, 1);
  append_u32(expected, 24);
  append_u32(expected, 18);
  append_u32(expected, 7);
  for (double value : b.field()) {
    const std::uint64_t bits = std::bit_cast<std::uint64_t>(value);
    for (int shift = 0; shift < 64; shift += 8) {
      expected.push_back(static_cast<unsigned char>((bits >> shift) & 0xFFu));
    }
  }
  CHECK(read_bytes(file) == expected);
  std::filesystem::remove_all(dir);
}

TEST_CASE("frames: unknown version is an error") {
  const auto dir = unique_temp_dir("version");
  const auto good = dir / "good.bin";
  const auto bad = dir / "bad.bin";

  auto cfg = base_config();
  cfg.grid_w = 8;
  cfg.grid_h = 6;
  bench b{cfg};
  b.run(1);
  b.snapshot(good);

  auto bytes = read_bytes(good);
  REQUIRE(bytes.size() > 8);
  bytes[4] = 2; // версия u32 LE = 2
  bytes[5] = 0;
  bytes[6] = 0;
  bytes[7] = 0;
  {
    std::ofstream out(bad, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
  }
  CHECK_THROWS_AS(read_frame(bad), error);

  auto broken = read_bytes(good);
  broken[0] = 'X';
  const auto bad_magic = dir / "bad_magic.bin";
  {
    std::ofstream out(bad_magic, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(broken.data()),
              static_cast<std::streamsize>(broken.size()));
  }
  CHECK_THROWS_AS(read_frame(bad_magic), error);
  std::filesystem::remove_all(dir);
}

TEST_CASE("frames: variant K=32 automatic frames appear at steps 32 and 64") {
  const auto dir = unique_temp_dir("k32");
  auto cfg = base_config();
  cfg.grid_w = 16;
  cfg.grid_h = 12;
  cfg.threads = 2;
  cfg.areas = 3;
  cfg.eps_amp = 0.0;
  cfg.snapshot_dir = dir;
  REQUIRE(cfg.snapshot_every == 32);

  bench b{cfg};
  b.run(70);

  CHECK(std::filesystem::exists(dir / "frame_0032.bin"));
  CHECK(std::filesystem::exists(dir / "frame_0064.bin"));
  CHECK_FALSE(std::filesystem::exists(dir / "frame_0000.bin"));
  CHECK_FALSE(std::filesystem::exists(dir / "frame_0031.bin"));
  CHECK_FALSE(std::filesystem::exists(dir / "frame_0070.bin"));

  const frame f32 = read_frame(dir / "frame_0032.bin");
  const frame f64 = read_frame(dir / "frame_0064.bin");
  CHECK(f32.step == 32);
  CHECK(f32.width == 16);
  CHECK(f32.height == 12);
  CHECK(f64.step == 64);
  CHECK(f64.data.size() == 16u * 12u);
  CHECK(all_finite(f32.data));
  CHECK(all_finite(f64.data));

  b.run(34); // глобальный шаг 104: следующее кратное — 96
  CHECK(std::filesystem::exists(dir / "frame_0096.bin"));
  CHECK(read_frame(dir / "frame_0096.bin").step == 96);
  std::filesystem::remove_all(dir);
}

TEST_CASE("metrics: steps_done matches actual steps and stats fields") {
  auto cfg = base_config();
  cfg.grid_w = 20;
  cfg.grid_h = 16;
  cfg.threads = 3;
  cfg.areas = 5;
  cfg.eps_amp = 0.0;
  cfg.record_energy = true;

  bench b{cfg};
  CHECK(b.steps_done() == 0);
  b.run(5);
  CHECK(b.steps_done() == 5);
  b.run(7);
  CHECK(b.steps_done() == 12);
  b.run(3);
  CHECK(b.steps_done() == 15);

  const auto m = b.stats();
  CHECK(m.steps == 15);
  CHECK(m.threads == 3);
  CHECK(m.areas == 5);
  REQUIRE(m.energy_profile.size() == 15);
  for (double e : m.energy_profile) {
    CHECK(std::isfinite(e));
    CHECK(e >= 0.0);
  }
  CHECK(all_finite(b.field()));
}
