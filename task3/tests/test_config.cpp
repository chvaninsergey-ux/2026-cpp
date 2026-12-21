#include "common.hpp"
#include "helpers.hpp"
#include "wavebench/wavebench.hpp"

#include <cmath>
#include <doctest.h>

using namespace wavebench;
using namespace test_helpers;

TEST_CASE("config: rejects rho above CFL, bad grid sizes and missing initial") {
  SUBCASE("rho above 1/sqrt(2)") {
    config cfg = base_config();
    cfg.rho = 0.71;
    CHECK_THROWS_AS(bench{cfg}, config_error);
  }
  SUBCASE("zero width") {
    config cfg = base_config();
    cfg.grid_w = 0;
    CHECK_THROWS_AS(bench{cfg}, config_error);
  }
  SUBCASE("one-row grid") {
    config cfg = base_config();
    cfg.grid_h = 1;
    CHECK_THROWS_AS(bench{cfg}, config_error);
  }
  SUBCASE("missing initial") {
    config cfg = base_config();
    cfg.initial = nullptr;
    CHECK_THROWS_AS(bench{cfg}, config_error);
  }
  SUBCASE("negative rho") {
    config cfg = base_config();
    cfg.rho = -0.1;
    CHECK_THROWS_AS(bench{cfg}, config_error);
  }
  SUBCASE("negative gamma") {
    config cfg = base_config();
    cfg.gamma = -0.01;
    CHECK_THROWS_AS(bench{cfg}, config_error);
  }
}

TEST_CASE("config: accepts CFL boundary rho = 1/sqrt(2)") {
  config cfg = base_config();
  cfg.rho = 1.0 / std::sqrt(2.0);
  CHECK_NOTHROW(bench{cfg});
  bench b{cfg};
  CHECK_NOTHROW(b.run(2));
  CHECK(b.steps_done() == 2);
}

TEST_CASE("misconception 10: CFL is validated before any run") {
  config cfg = base_config();
  cfg.rho = 0.9;
  bool failed_in_constructor = false;
  try {
    bench b{cfg};
  } catch (const config_error&) {
    failed_in_constructor = true;
  }
  CHECK(failed_in_constructor);
}

TEST_CASE("config: variant 8 defaults") {
  config cfg;
  CHECK(cfg.gamma == doctest::Approx(0.05));
  CHECK(cfg.edges == boundary::periodic);
  CHECK(cfg.snapshot_every == 32);
  CHECK(cfg.rho == doctest::Approx(0.5));
  cfg.initial = periodic_mode;
  cfg.eps_amp = 0.0;
  bench b{cfg};
  const auto m = b.stats();
  CHECK(m.threads >= 2);
  CHECK(m.threads <= 16);
  CHECK(m.areas == m.threads);
}
