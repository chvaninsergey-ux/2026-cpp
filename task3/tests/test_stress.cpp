#include "common.hpp"
#include "helpers.hpp"
#include "wavebench/wavebench.hpp"

#include <doctest.h>

using namespace wavebench;
using namespace test_helpers;

TEST_CASE("stress: 8 threads, 512x512, 2000 steps, clean under TSAN and ASan") {
  auto cfg = base_config();
  cfg.grid_w = 512;
  cfg.grid_h = 512;
  cfg.rho = 0.5;
  cfg.gamma = 0.05;
  cfg.edges = boundary::periodic;
  cfg.initial = periodic_mode;
  cfg.threads = 8;
  cfg.areas = 16;
  cfg.eps_amp = 0.0;

  bench b{cfg};
  b.run(2000);
  CHECK(b.steps_done() == 2000);
  CHECK(all_finite(b.field()));
}
