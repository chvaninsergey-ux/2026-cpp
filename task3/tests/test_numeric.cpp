#include "common.hpp"
#include "helpers.hpp"
#include "oracle.hpp"
#include "wavebench/wavebench.hpp"

#include <algorithm>
#include <cmath>
#include <doctest.h>
#include <numbers>
#include <vector>

using namespace wavebench;
using namespace test_helpers;

TEST_CASE(
    "serial reference: 16x12, 50 steps match test-local oracle bit-for-bit") {
  auto cfg = base_config();
  cfg.grid_w = 16;
  cfg.grid_h = 12;
  cfg.threads = 1;
  cfg.areas = 1;
  cfg.initial = periodic_mode;

  auto reference = oracle::build(16, 12, cfg.rho, cfg.gamma, 2, periodic_mode);
  oracle::advance(reference, 50);

  bench b{cfg};
  b.run(50);
  CHECK(b.steps_done() == 50);
  CHECK(bitwise_equal(b.field(), reference.curr));
}

TEST_CASE("multithreaded 256x256 200 steps matches oracle bit-for-bit "
          "(misconception 6)") {
  auto cfg = base_config();
  cfg.grid_w = 256;
  cfg.grid_h = 256;
  cfg.initial = periodic_mode;

  auto reference =
      oracle::build(256, 256, cfg.rho, cfg.gamma, 2, periodic_mode);
  oracle::advance(reference, 200);

  for (std::size_t threads : {std::size_t{1}, std::size_t{2}, std::size_t{4}}) {
    cfg.threads = threads;
    cfg.areas = 7;
    bench b{cfg};
    b.run(200);
    CHECK(b.steps_done() == 200);
    CHECK(bitwise_equal(b.field(), reference.curr));
    const auto m = b.stats();
    CHECK(m.threads == threads);
    CHECK(m.areas == 7);
    CHECK(m.steps == 200);
  }
}

TEST_CASE("control run KP: hand-computed two steps at nodes (5,4) and (0,4)") {
  constexpr double pi = std::numbers::pi_v<double>;
  auto cfg = base_config();
  cfg.grid_w = 12;
  cfg.grid_h = 9;
  cfg.rho = 0.5;
  cfg.gamma = 0.05;
  cfg.edges = boundary::periodic;
  cfg.threads = 1;
  cfg.areas = 1;
  cfg.initial = [pi](double x, double y) {
    const double i = static_cast<double>(std::llround(x * 12.0));
    const double j = static_cast<double>(std::llround(y * 9.0));
    return 0.1 * std::sin(pi * i / 11.0) * std::sin(pi * j / 8.0);
  };

  bench b{cfg};
  b.run(1);
  const auto& f1 = b.field();
  const double u1_54 = f1[5 * 9 + 4];
  const double u1_04 = f1[0 * 9 + 4];
  CHECK(std::fabs(u1_54 - 0.09321012448061647) < 1e-12);
  CHECK(std::fabs(u1_04 - 0.00704331392103574) < 1e-12);

  b.run(1);
  const auto& f2 = b.field();
  CHECK(std::fabs(f2[5 * 9 + 4] - 0.0821469736548876) < 1e-12);
  CHECK(std::fabs(f2[0 * 9 + 4] - 0.018514238235063037) < 1e-12);
}

TEST_CASE("misconception 1: both u^n and u^{n-1} participate in the stencil") {
  auto cfg = base_config();
  cfg.grid_w = 16;
  cfg.grid_h = 12;
  cfg.initial = periodic_mode;
  cfg.initial_prev = [](double x, double y) {
    return 0.2 * std::cos(2.0 * std::numbers::pi * x) *
           std::cos(2.0 * std::numbers::pi * y);
  };
  cfg.threads = 2;
  cfg.areas = 3;

  auto reference = oracle::build(16, 12, cfg.rho, cfg.gamma, 2, periodic_mode,
                                 cfg.initial_prev);
  oracle::advance(reference, 3);
  bench b{cfg};
  b.run(3);
  CHECK(bitwise_equal(b.field(), reference.curr));

  auto cfg_default = base_config();
  cfg_default.initial = periodic_mode;
  bench b_default{cfg_default};
  b_default.run(3);
  CHECK(!bitwise_equal(b.field(), b_default.field()));
}

TEST_CASE(
    "misconception 2: damping is applied to u^n - u^{n-1}, not field-wide") {
  auto cfg = base_config();
  cfg.grid_w = 8;
  cfg.grid_h = 8;
  cfg.rho = 0.5;
  cfg.gamma = 0.05;
  cfg.edges = boundary::periodic;
  cfg.initial = [](double, double) { return 0.5; };
  cfg.initial_prev = [](double, double) { return 0.4; };
  cfg.threads = 1;
  cfg.areas = 1;

  bench b{cfg};
  b.run(1);
  // 2*0.5 - 0.4 - gamma*rho*(0.5 - 0.4) = 0.6 - 0.0025 = 0.5975.
  for (double value : b.field()) {
    CHECK(value == doctest::Approx(0.5975).epsilon(1e-14));
  }
  CHECK(b.field()[0] != doctest::Approx(0.5 * (1.0 - cfg.gamma)));
}

TEST_CASE("misconception 3: barrier is between steps and handles many areas") {
  auto cfg = base_config();
  cfg.grid_w = 48;
  cfg.grid_h = 32;
  cfg.threads = 3;
  cfg.areas = 11;
  cfg.initial = periodic_mode;
  cfg.eps_amp = 0.0;

  auto reference = oracle::build(48, 32, cfg.rho, cfg.gamma, 2, periodic_mode);
  oracle::advance(reference, 25);
  bench b{cfg};
  const bool finished =
      run_with_timeout([&] { b.run(25); }, std::chrono::seconds(10));
  CHECK(finished);
  CHECK(b.steps_done() == 25);
  CHECK(bitwise_equal(b.field(), reference.curr));
}
