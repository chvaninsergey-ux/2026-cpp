#include "detail.hpp"

#include <algorithm>
#include <atomic>
#include <barrier>
#include <cmath>
#include <exception>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace wavebench {

namespace {

void atomic_update_max(std::atomic<double>& target, double value) {
  double expected = target.load(std::memory_order_relaxed);
  while (value > expected && !target.compare_exchange_weak(
                                 expected, value, std::memory_order_relaxed,
                                 std::memory_order_relaxed)) {
  }
}

struct run_shared {
  std::size_t step_index = 0;
  bool keep_going = true;
  std::atomic<double> max_abs{0.0};
  std::atomic<bool> error_flag{false};
  std::mutex error_mutex;
  bool has_error = false;
  std::size_t error_step = 0;
  std::size_t error_area = 0;
  std::size_t error_row = 0;
  std::size_t error_col = 0;
  std::mutex exception_mutex;
  std::exception_ptr worker_exception;
};

} // namespace

struct bench::impl {
  config cfg;
  std::vector<detail::area_range> areas;
  std::vector<std::vector<double>> layers;
  double rho2 = 0.0;
  double gamma_rho = 0.0;

  mutable std::atomic<bool> running{false};
  std::atomic<bool> stop_requested{false};
  std::atomic<std::size_t> steps_done{0};

  mutable std::mutex energy_mutex;
  std::vector<double> energy_profile;

  void record_error(run_shared& shared, std::size_t step, std::size_t area,
                    std::size_t row, std::size_t col) {
    std::lock_guard<std::mutex> lock(shared.error_mutex);
    if (!shared.has_error) {
      shared.has_error = true;
      shared.error_step = step;
      shared.error_area = area;
      shared.error_row = row;
      shared.error_col = col;
    }
  }
};

bench::bench(config cfg) : impl_(std::make_unique<impl>()) {
  impl_->cfg = detail::resolve_config(std::move(cfg));
  const auto& c = impl_->cfg;
  impl_->areas = detail::make_stripes(c.grid_h, c.areas);
  impl_->rho2 = c.rho * c.rho;
  impl_->gamma_rho = c.gamma * c.rho;

  const std::size_t cells = c.grid_w * c.grid_h;
  impl_->layers.assign(3, std::vector<double>(cells, 0.0));
  // Layer mapping for step n: curr = n % 3, prev = (n + 2) % 3,
  // next = (n + 1) % 3. Initially u^0 is in layer 0 and u^-1 in layer 2.
  detail::init_field(impl_->layers[0], c.grid_w, c.grid_h, c.edges, c.initial);
  detail::init_field(impl_->layers[2], c.grid_w, c.grid_h, c.edges,
                     c.initial_prev);
}

bench::~bench() = default;

void bench::run(std::size_t max_steps) {
  bool expected = false;
  if (!impl_->running.compare_exchange_strong(expected, true)) {
    throw error("run() is already active");
  }

  struct active_guard {
    std::atomic<bool>& flag;
    ~active_guard() {
      flag.store(false, std::memory_order_release);
    }
  } guard{impl_->running};

  if (max_steps == 0) {
    return;
  }

  impl_->stop_requested.store(false, std::memory_order_release);

  const auto& c = impl_->cfg;
  const std::size_t thread_count = c.threads;
  const std::size_t w = c.grid_w;
  const std::size_t h = c.grid_h;

  run_shared shared;
  shared.step_index = impl_->steps_done.load(std::memory_order_relaxed);
  shared.keep_going = true;
  shared.max_abs.store(0.0, std::memory_order_relaxed);
  shared.error_flag.store(false, std::memory_order_relaxed);

  std::barrier<> bar(thread_count + 1);

  auto worker = [&](std::size_t thread_index) {
    for (;;) {
      try {
        const std::size_t n = shared.step_index;
        const std::size_t curr_idx = n % 3;
        const std::size_t next_idx = (n + 1) % 3;
        const std::size_t prev_idx = (n + 2) % 3;
        auto& next = impl_->layers[next_idx];
        const auto& curr = impl_->layers[curr_idx];
        const auto& prev = impl_->layers[prev_idx];

        for (std::size_t a = thread_index; a < impl_->areas.size();
             a += thread_count) {
          const auto& area = impl_->areas[a];
          detail::compute_area(next, curr, prev, w, h, impl_->rho2,
                               impl_->gamma_rho, c.edges, area);
          if (c.post_area_hook) {
            try {
              c.post_area_hook(n + 1, a, next);
            } catch (...) {
              std::lock_guard<std::mutex> lock(shared.exception_mutex);
              if (!shared.worker_exception) {
                shared.worker_exception = std::current_exception();
              }
              shared.error_flag.store(true, std::memory_order_relaxed);
            }
          }
          bool local_bad = false;
          std::size_t bad_row = 0;
          std::size_t bad_col = 0;
          double local_max = 0.0;
          for (std::size_t i = 0; i < w; ++i) {
            const std::size_t base = i * h;
            for (std::size_t j = area.j_begin; j < area.j_end; ++j) {
              const double value = next[base + j];
              if (!std::isfinite(value)) {
                if (!local_bad) {
                  local_bad = true;
                  bad_row = i;
                  bad_col = j;
                }
              } else {
                const double magnitude = std::fabs(value);
                if (magnitude > local_max) {
                  local_max = magnitude;
                }
              }
            }
          }
          if (local_bad) {
            impl_->record_error(shared, n + 1, a, bad_row, bad_col);
            shared.error_flag.store(true, std::memory_order_relaxed);
          }
          if (local_max > 0.0) {
            atomic_update_max(shared.max_abs, local_max);
          }
        }
      } catch (...) {
        std::lock_guard<std::mutex> lock(shared.exception_mutex);
        if (!shared.worker_exception) {
          shared.worker_exception = std::current_exception();
        }
        shared.error_flag.store(true, std::memory_order_relaxed);
      }

      bar.arrive_and_wait(); // all areas finished writing the new layer
      bar.arrive_and_wait(); // coordinator processed the step
      if (!shared.keep_going) {
        break;
      }
    }
  };

  std::vector<std::thread> workers;
  workers.reserve(thread_count);
  for (std::size_t t = 0; t < thread_count; ++t) {
    workers.emplace_back(worker, t);
  }

  std::size_t done_this_run = 0;
  bool has_numerics = false;
  std::size_t numerics_step = 0;
  std::size_t numerics_area = 0;
  std::size_t numerics_row = 0;
  std::size_t numerics_col = 0;
  std::exception_ptr host_exception;
  std::exception_ptr worker_exception;

  for (;;) {
    bar.arrive_and_wait(); // computation barrier

    const std::size_t n = shared.step_index;
    const std::size_t completed_step = n + 1;
    impl_->steps_done.store(completed_step, std::memory_order_release);

    const bool error_flag = shared.error_flag.load(std::memory_order_relaxed);
    {
      std::lock_guard<std::mutex> lock(shared.error_mutex);
      if (shared.has_error) {
        has_numerics = true;
        numerics_step = shared.error_step;
        numerics_area = shared.error_area;
        numerics_row = shared.error_row;
        numerics_col = shared.error_col;
      }
    }
    {
      std::lock_guard<std::mutex> lock(shared.exception_mutex);
      worker_exception = shared.worker_exception;
    }

    bool keep_going = false;
    const bool failed = error_flag || has_numerics || worker_exception;

    if (!failed) {
      try {
        if (c.record_energy) {
          const double energy = detail::compute_energy(
              impl_->layers[(n + 1) % 3], impl_->layers[n % 3],
              impl_->layers[(n + 2) % 3], w, h, c.rho, c.edges);
          std::lock_guard<std::mutex> lock(impl_->energy_mutex);
          impl_->energy_profile.push_back(energy);
        }
        if (c.step_hook) {
          c.step_hook(completed_step);
        }
        if (!c.snapshot_dir.empty() && c.snapshot_every > 0 &&
            completed_step % c.snapshot_every == 0) {
          const auto file =
              c.snapshot_dir / detail::frame_filename(completed_step);
          detail::write_frame_file(file, static_cast<std::uint32_t>(w),
                                   static_cast<std::uint32_t>(h),
                                   static_cast<std::uint32_t>(completed_step),
                                   impl_->layers[(n + 1) % 3]);
        }
      } catch (...) {
        host_exception = std::current_exception();
      }

      ++done_this_run;
      const double max_abs = shared.max_abs.load(std::memory_order_relaxed);
      const bool button = impl_->stop_requested.load(std::memory_order_acquire);
      const bool small_amplitude = c.eps_amp > 0.0 && max_abs < c.eps_amp;
      const bool limit_reached = done_this_run >= max_steps;
      keep_going = !(button || small_amplitude || limit_reached ||
                     host_exception != nullptr);
    }

    if (keep_going) {
      shared.step_index = n + 1;
      shared.max_abs.store(0.0, std::memory_order_relaxed);
      shared.error_flag.store(false, std::memory_order_relaxed);
      {
        std::lock_guard<std::mutex> lock(shared.error_mutex);
        shared.has_error = false;
        shared.error_step = 0;
        shared.error_area = 0;
        shared.error_row = 0;
        shared.error_col = 0;
      }
      {
        std::lock_guard<std::mutex> lock(shared.exception_mutex);
        shared.worker_exception = nullptr;
      }
    }
    shared.keep_going = keep_going;
    bar.arrive_and_wait(); // decision barrier

    if (!keep_going) {
      break;
    }
  }

  for (auto& thread : workers) {
    thread.join();
  }

  if (worker_exception) {
    std::rethrow_exception(worker_exception);
  }
  if (has_numerics) {
    throw numerics_error(
        "non-finite value in area " + std::to_string(numerics_area) +
            " at step " + std::to_string(numerics_step) + " node (" +
            std::to_string(numerics_row) + ", " + std::to_string(numerics_col) +
            ")",
        numerics_step, numerics_area, numerics_row, numerics_col);
  }
  if (host_exception) {
    std::rethrow_exception(host_exception);
  }
}

void bench::stop() noexcept {
  impl_->stop_requested.store(true, std::memory_order_release);
}

void bench::snapshot(const std::filesystem::path& file) const {
  if (impl_->running.load(std::memory_order_acquire)) {
    throw error("snapshot() is not allowed during active run()");
  }
  const auto& c = impl_->cfg;
  const std::size_t step = impl_->steps_done.load(std::memory_order_acquire);
  const auto& data = impl_->layers[step % 3];
  detail::write_frame_file(file, static_cast<std::uint32_t>(c.grid_w),
                           static_cast<std::uint32_t>(c.grid_h),
                           static_cast<std::uint32_t>(step), data);
}

const std::vector<double>& bench::field() const {
  if (impl_->running.load(std::memory_order_acquire)) {
    throw error("field() is not allowed during active run()");
  }
  const std::size_t step = impl_->steps_done.load(std::memory_order_acquire);
  return impl_->layers[step % 3];
}

std::size_t bench::steps_done() const noexcept {
  return impl_->steps_done.load(std::memory_order_acquire);
}

bench::metrics bench::stats() const {
  metrics result;
  result.steps = impl_->steps_done.load(std::memory_order_acquire);
  result.threads = impl_->cfg.threads;
  result.areas = impl_->cfg.areas;
  {
    std::lock_guard<std::mutex> lock(impl_->energy_mutex);
    result.energy_profile = impl_->energy_profile;
  }
  return result;
}

} // namespace wavebench
