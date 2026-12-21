#pragma once

#include "wavebench/wavebench.hpp"

#include <cmath>
#include <numbers>

namespace test_helpers {

inline double periodic_mode(double x, double y) {
  constexpr double pi = std::numbers::pi_v<double>;
  return 0.1 * std::sin(2.0 * pi * x) * std::sin(2.0 * pi * y);
}

inline double clamped_mode(double x, double y) {
  constexpr double pi = std::numbers::pi_v<double>;
  return 0.1 * std::sin(pi * x) * std::sin(pi * y);
}

inline wavebench::config base_config() {
  wavebench::config cfg;
  cfg.grid_w = 16;
  cfg.grid_h = 12;
  cfg.rho = 0.5;
  cfg.gamma = 0.05;
  cfg.initial = periodic_mode;
  cfg.edges = wavebench::boundary::periodic;
  cfg.threads = 1;
  cfg.areas = 1;
  cfg.eps_amp = 0.0; // отключает ранний останов, если тест не включит его
  cfg.snapshot_every = 32;
  return cfg;
}

} // namespace test_helpers
