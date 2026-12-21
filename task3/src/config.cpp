#include "detail.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
#include <thread>

namespace wavebench {

numerics_error::numerics_error(std::string message, std::size_t step,
                               std::size_t area, std::size_t row,
                               std::size_t col)
    : error(std::move(message)), step_(step), area_(area), row_(row),
      col_(col) {
}

namespace detail {

std::size_t resolve_threads(std::size_t requested) {
  if (requested != 0) {
    return requested;
  }
  const unsigned hw = std::thread::hardware_concurrency();
  return static_cast<std::size_t>(std::clamp(hw == 0 ? 2u : hw, 2u, 16u));
}

config resolve_config(config cfg) {
  if (cfg.grid_w < 2 || cfg.grid_h < 2) {
    throw config_error("grid dimensions must be at least 2x2");
  }
  const std::size_t max_size = std::numeric_limits<std::size_t>::max();
  if (cfg.grid_w > max_size / cfg.grid_h) {
    throw config_error("grid size overflows size_t");
  }
  const std::size_t cells = cfg.grid_w * cfg.grid_h;
  if (cells > max_size / sizeof(double)) {
    throw config_error("grid allocation size overflows size_t");
  }
  if (!std::isfinite(cfg.rho) || cfg.rho < 0.0) {
    throw config_error("rho must be finite and non-negative");
  }
  const double cfl_limit = 1.0 / std::sqrt(2.0);
  if (cfg.rho > cfl_limit) {
    throw config_error("CFL violated: rho > 1/sqrt(2)");
  }
  if (!std::isfinite(cfg.gamma) || cfg.gamma < 0.0) {
    throw config_error("gamma must be finite and non-negative");
  }
  if (!cfg.initial) {
    throw config_error("initial profile is required");
  }
  if (!cfg.initial_prev) {
    cfg.initial_prev = cfg.initial;
  }
  if (cfg.threads == 0) {
    cfg.threads = resolve_threads(0);
  }
  if (cfg.threads < 1) {
    throw config_error("threads must be at least 1");
  }
  if (cfg.areas == 0) {
    cfg.areas = cfg.threads;
  }
  if (cfg.areas < 1) {
    throw config_error("areas must be at least 1");
  }
  if (!std::isfinite(cfg.eps_amp) || cfg.eps_amp < 0.0) {
    throw config_error("eps_amp must be finite and non-negative");
  }
  if (cfg.snapshot_every < 1) {
    throw config_error("snapshot_every must be at least 1");
  }
  return cfg;
}

std::vector<area_range> make_stripes(std::size_t rows, std::size_t areas) {
  std::vector<area_range> result;
  result.reserve(areas);
  const std::size_t base = rows / areas;
  const std::size_t rem = rows % areas;
  std::size_t row = 0;
  for (std::size_t a = 0; a < areas; ++a) {
    const std::size_t count = base + (a < rem ? 1 : 0);
    result.push_back(area_range{row, row + count});
    row += count;
  }
  return result;
}

std::string frame_filename(std::size_t step) {
  std::ostringstream out;
  out << "frame_";
  const std::string digits = std::to_string(step);
  if (digits.size() < 4) {
    out << std::string(4 - digits.size(), '0');
  }
  out << digits << ".bin";
  return out.str();
}

} // namespace detail
} // namespace wavebench
