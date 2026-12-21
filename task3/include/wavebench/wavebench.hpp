#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace wavebench {

class error : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

class config_error : public error {
public:
  using error::error;
};

class numerics_error : public error {
public:
  numerics_error(std::string message, std::size_t step, std::size_t area,
                 std::size_t row, std::size_t col);

  std::size_t step() const noexcept {
    return step_;
  }
  std::size_t area() const noexcept {
    return area_;
  }
  std::size_t row() const noexcept {
    return row_;
  }
  std::size_t col() const noexcept {
    return col_;
  }

private:
  std::size_t step_;
  std::size_t area_;
  std::size_t row_;
  std::size_t col_;
};

using field_fn = std::function<double(double x, double y)>;

enum class boundary {
  clamped,    // T = 0: u = 0 on the boundary, boundary nodes are not updated
  reflecting, // T = 1: mirror ghost nodes, du/dn = 0
  periodic    // T = 2: torus
};

struct config {
  std::size_t grid_w = 256;
  std::size_t grid_h = 256;
  double rho = 0.5;

  // Variant H = 1: gamma = 0.05 * (1 + (8 mod 4)) = 0.05.
  double gamma = 0.05;

  field_fn initial;
  field_fn initial_prev;

  // Variant T = 2.
  boundary edges = boundary::periodic;

  // Variant W = 1: 0 means clamp(hardware_concurrency, 2, 16).
  std::size_t threads = 0;

  // Variant G = 0: horizontal stripes. 0 means equal to resolved threads.
  std::size_t areas = 0;

  // Variant S = 1: stop after a step when max|u| < eps_amp.
  // Set to 0 to disable the amplitude criterion.
  double eps_amp = 1e-6;

  // Variant K = 32: automatic snapshots every snapshot_every steps.
  // Automatic snapshots are written only when snapshot_dir is non-empty.
  std::filesystem::path snapshot_dir;
  std::size_t snapshot_every = 32;

  // Optional profile of E^n (disabled by default because it costs one pass
  // over the grid per step).
  bool record_energy = false;

  // Test hooks. post_area_hook is called by a worker after an area of the
  // new layer (layer is row-major, index = i * grid_h + j) has been computed.
  // step is the number of the completed step (1-based). Hooks must not throw
  // and must only modify cells belonging to the given area.
  std::function<void(std::size_t step, std::size_t area,
                     std::vector<double>& layer)>
      post_area_hook;

  // Called by the coordinator after a step is committed, before the stop
  // decision. Must not throw.
  std::function<void(std::size_t step)> step_hook;
};

struct frame {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint32_t step = 0;
  std::vector<double> data;
};

// Reads a WBCH v1 frame. Throws wavebench::error on bad magic, version,
// truncation or size mismatch.
frame read_frame(const std::filesystem::path& file);

class bench {
public:
  explicit bench(config cfg);
  ~bench();

  bench(const bench&) = delete;
  bench& operator=(const bench&) = delete;
  bench(bench&&) = delete;
  bench& operator=(bench&&) = delete;

  // Performs at most max_steps additional steps from the current frame.
  // Throws config_error never (validation is in the constructor); throws
  // error on access violations, numerics_error on NaN/Inf.
  void run(std::size_t max_steps);

  // Cooperative stop: the current step is completed, then run() returns.
  void stop() noexcept;

  // Available only when run() is not active; otherwise throws error.
  void snapshot(const std::filesystem::path& file) const;
  const std::vector<double>& field() const;

  std::size_t steps_done() const noexcept;

  struct metrics {
    std::size_t steps = 0;
    std::size_t threads = 0;
    std::size_t areas = 0;
    std::vector<double> energy_profile;
  };
  metrics stats() const;

private:
  struct impl;
  std::unique_ptr<impl> impl_;
};

} // namespace wavebench
