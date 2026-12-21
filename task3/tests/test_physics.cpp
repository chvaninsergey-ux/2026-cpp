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

TEST_CASE("edges T=0: clamped boundary nodes are zero and never updated "
          "(misconception 4)") {
  auto cfg = base_config();
  cfg.grid_w = 24;
  cfg.grid_h = 18;
  cfg.edges = boundary::clamped;
  cfg.gamma = 0.05;
  cfg.threads = 2;
  cfg.areas = 5;
  const auto initial = [](double x, double y) {
    constexpr double pi = std::numbers::pi_v<double>;
    return 0.5 + 0.2 * std::sin(pi * x) * std::sin(pi * y);
  };
  cfg.initial = initial;

  bench b{cfg};
  const auto& f0 = b.field();
  for (std::size_t i = 0; i < cfg.grid_w; ++i) {
    for (std::size_t j = 0; j < cfg.grid_h; ++j) {
      if (i == 0 || j == 0 || i + 1 == cfg.grid_w || j + 1 == cfg.grid_h) {
        CHECK(f0[i * cfg.grid_h + j] == 0.0);
      }
    }
  }
  CHECK(max_abs(f0) > 0.1);

  auto reference =
      oracle::build(cfg.grid_w, cfg.grid_h, cfg.rho, cfg.gamma, 0, initial);
  oracle::advance(reference, 10);
  b.run(10);
  const auto& f = b.field();
  CHECK(bitwise_equal(f, reference.curr));
  for (std::size_t i = 0; i < cfg.grid_w; ++i) {
    for (std::size_t j = 0; j < cfg.grid_h; ++j) {
      if (i == 0 || j == 0 || i + 1 == cfg.grid_w || j + 1 == cfg.grid_h) {
        CHECK(f[i * cfg.grid_h + j] == 0.0);
      }
    }
  }
}

TEST_CASE("edges T=1: reflecting wave returns and preserves mirror symmetry "
          "(misconception 5)") {
  auto cfg = base_config();
  cfg.grid_w = 24;
  cfg.grid_h = 20;
  cfg.edges = boundary::reflecting;
  cfg.gamma = 0.05;
  cfg.threads = 2;
  cfg.areas = 3;
  cfg.initial = clamped_mode;

  bench b{cfg};
  b.run(100);
  const auto& f = b.field();
  const std::size_t w = cfg.grid_w;
  const std::size_t h = cfg.grid_h;
  for (std::size_t i = 0; i < w; ++i) {
    for (std::size_t j = 0; j < h; ++j) {
      const double a = f[i * h + j];
      const double bx = f[(w - 1 - i) * h + j];
      const double by = f[i * h + (h - 1 - j)];
      CHECK(std::fabs(a - bx) <= 1e-12);
      CHECK(std::fabs(a - by) <= 1e-12);
    }
  }
  CHECK(max_abs(f) > 1e-4);
}

TEST_CASE("edges T=2: periodic perturbation leaving right enters from left "
          "(misconception 5)") {
  auto cfg = base_config();
  cfg.grid_w = 20;
  cfg.grid_h = 12;
  cfg.edges = boundary::periodic;
  cfg.rho = 0.5;
  cfg.gamma = 0.0;
  cfg.threads = 2;
  cfg.areas = 3;
  const auto initial = [](double x, double y) {
    if (x >= 0.85 && std::fabs(y - 0.5) < 0.1) {
      return 0.1;
    }
    return 0.0;
  };
  cfg.initial = initial;

  bench b{cfg};
  const std::size_t h = cfg.grid_h;
  double left_before = 0.0;
  for (std::size_t j = 0; j < h; ++j) {
    left_before = std::max(left_before, std::fabs(b.field()[j]));
  }
  CHECK(left_before == 0.0);

  auto reference =
      oracle::build(cfg.grid_w, cfg.grid_h, cfg.rho, cfg.gamma, 2, initial);
  oracle::advance(reference, 6);
  b.run(6);
  CHECK(bitwise_equal(b.field(), reference.curr));

  double left_after = 0.0;
  for (std::size_t j = 0; j < h; ++j) {
    left_after = std::max(left_after, std::fabs(b.field()[j]));
  }
  CHECK(left_after > 1e-6);
}

TEST_CASE("energy H=1: excitation energy is monotonically non-increasing") {
  auto cfg = base_config();
  cfg.grid_w = 32;
  cfg.grid_h = 32;
  cfg.rho = 0.5;
  cfg.gamma = 0.05;
  cfg.edges = boundary::periodic;
  cfg.initial = periodic_mode;

  oracle::state s = oracle::build(32, 32, cfg.rho, cfg.gamma, 2, periodic_mode);
  const double tolerance = 1e-10;
  double previous = oracle::energy(s);
  CHECK(previous > 0.0);
  for (int n = 0; n < 400; ++n) {
    oracle::step(s);
    const double current = oracle::energy(s);
    CHECK(current <= previous * (1.0 + tolerance) + 1e-15);
    previous = current;
  }
  CHECK(previous < oracle::energy(oracle::build(32, 32, cfg.rho, cfg.gamma, 2,
                                                periodic_mode)));
}

TEST_CASE("energy gamma=0: measured O(dt^2) drift on 32x32 over 1000 steps") {
  auto cfg = base_config();
  cfg.grid_w = 32;
  cfg.grid_h = 32;
  cfg.rho = 0.5;
  cfg.gamma = 0.0;
  cfg.edges = boundary::periodic;
  cfg.initial = periodic_mode;

  oracle::state s = oracle::build(32, 32, cfg.rho, cfg.gamma, 2, periodic_mode);
  const double e0 = oracle::energy(s);
  oracle::advance(s, 1000);
  const double e1 = oracle::energy(s);
  CHECK(e0 > 0.0);
  // Измеренный относительный дрейф на этой сетке около 1.38e-3.
  CHECK(std::fabs(e1 - e0) / e0 <= 2e-3);
}

TEST_CASE("symmetry: symmetric initial data remain symmetric after 100 steps") {
  auto cfg = base_config();
  cfg.grid_w = 24;
  cfg.grid_h = 20;
  cfg.edges = boundary::periodic;
  cfg.gamma = 0.05;
  cfg.threads = 2;
  cfg.areas = 4;
  cfg.initial = [](double x, double y) {
    constexpr double pi = std::numbers::pi_v<double>;
    return 0.1 * std::cos(2.0 * pi * x) * std::cos(2.0 * pi * y);
  };

  bench b{cfg};
  b.run(100);
  const auto& f = b.field();
  const std::size_t w = cfg.grid_w;
  const std::size_t h = cfg.grid_h;
  for (std::size_t i = 0; i < w; ++i) {
    for (std::size_t j = 0; j < h; ++j) {
      const double a = f[i * h + j];
      const double reflected = f[((w - i) % w) * h + ((h - j) % h)];
      CHECK(std::fabs(a - reflected) <= 1e-12);
    }
  }
}

TEST_CASE(
    "convergence T=0: standing wave error drops about 4x on refined grid") {
  constexpr double pi = std::numbers::pi_v<double>;
  const double physical_time = 0.5;
  const double omega = pi * std::sqrt(2.0);
  const auto exact = [=](double x, double y, double t) {
    return std::sin(pi * x) * std::sin(pi * y) * std::cos(omega * t);
  };
  const auto initial = [pi](double x, double y) {
    return std::sin(pi * x) * std::sin(pi * y);
  };

  auto error_for = [&](std::size_t n) {
    auto cfg = base_config();
    cfg.grid_w = n;
    cfg.grid_h = n;
    cfg.rho = 0.5;
    cfg.gamma = 0.0;
    cfg.edges = boundary::clamped;
    cfg.initial = initial;
    cfg.threads = 2;
    cfg.areas = 4;
    cfg.eps_amp = 0.0;

    const double dx = 1.0 / static_cast<double>(n - 1);
    const double dt = cfg.rho * dx;
    // Точная стоячая волна при t = -dt; по умолчанию u^-1 = u^0 даёт ошибку
    // старта O(dt) и замаскировала бы второй порядок сходимости по
    // пространству.
    cfg.initial_prev = [initial, omega, dt](double x, double y) {
      return initial(x, y) * std::cos(omega * dt);
    };
    const std::size_t steps =
        static_cast<std::size_t>(std::llround(physical_time / dt));

    bench b{cfg};
    b.run(steps);
    const auto& f = b.field();
    double sum_sq = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
      const double x = static_cast<double>(i) * dx;
      for (std::size_t j = 0; j < n; ++j) {
        const double y = static_cast<double>(j) * dx;
        const double diff =
            f[i * n + j] - exact(x, y, static_cast<double>(steps) * dt);
        sum_sq += diff * diff;
      }
    }
    return std::sqrt(sum_sq / static_cast<double>(n * n));
  };

  const double err16 = error_for(16);
  const double err32 = error_for(32);
  CHECK(err16 > 0.0);
  CHECK(err32 > 0.0);
  CHECK(err32 < err16);
  const double ratio = err16 / err32;
  CHECK(ratio > 3.0);
  CHECK(ratio < 5.0);
}
