#include "common.hpp"
#include "helpers.hpp"
#include "oracle.hpp"
#include "wavebench/wavebench.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <doctest.h>
#include <filesystem>
#include <latch>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

using namespace wavebench;
using namespace test_helpers;

TEST_CASE(
    "early stop S: amplitude falls below eps and frame stays consistent") {
  auto cfg = base_config();
  cfg.grid_w = 24;
  cfg.grid_h = 24;
  cfg.rho = 0.5;
  cfg.gamma = 0.05;
  cfg.edges = boundary::periodic;
  cfg.initial = periodic_mode;
  cfg.threads = 2;
  cfg.areas = 4;
  cfg.eps_amp = 0.01;

  bench b{cfg};
  b.run(5000);
  const std::size_t steps = b.steps_done();
  CHECK(steps > 0);
  CHECK(steps < 5000);
  CHECK(max_abs(b.field()) < cfg.eps_amp);
  CHECK(all_finite(b.field()));

  auto reference = oracle::build(24, 24, cfg.rho, cfg.gamma, 2, periodic_mode);
  oracle::advance(reference, steps);
  CHECK(bitwise_equal(b.field(), reference.curr));
}

TEST_CASE("stop button from another thread: finishes in bounded time and "
          "keeps complete frame") {
  struct context {
    std::latch hook_entered{1};
    std::latch stop_done{1};
    std::atomic<bool> signaled{false};
    std::atomic<bool> stop_called{false};
  };
  auto ctx = std::make_shared<context>();

  auto cfg = base_config();
  cfg.grid_w = 64;
  cfg.grid_h = 64;
  cfg.threads = 2;
  cfg.areas = 4;
  cfg.eps_amp = 0.0;
  cfg.step_hook = [ctx](std::size_t step) {
    if (step == 5 && !ctx->signaled.exchange(true)) {
      ctx->hook_entered.count_down();
      ctx->stop_done.wait();
    }
  };

  auto b = std::make_shared<bench>(cfg);
  std::thread stopper([ctx, b] {
    ctx->hook_entered.wait();
    b->stop();
    ctx->stop_called.store(true);
    ctx->stop_done.count_down();
  });
  stopper.detach();

  const bool finished =
      run_with_timeout([b] { b->run(1'000'000); }, std::chrono::seconds(10));
  CHECK(finished);
  if (!finished) {
    return;
  }
  CHECK(ctx->stop_called.load());
  CHECK(b->steps_done() == 5);
  CHECK(all_finite(b->field()));
  CHECK(bitwise_equal(b->field(), [&] {
    auto reference =
        oracle::build(64, 64, cfg.rho, cfg.gamma, 2, periodic_mode);
    oracle::advance(reference, 5);
    return reference.curr;
  }()));
}

TEST_CASE("numerics error: injected NaN reports area/step/node, joins threads "
          "and destructor does not deadlock") {
  struct result {
    std::atomic<bool> got_error{false};
    std::atomic<bool> unexpected{false};
    std::atomic<bool> destroyed{false};
    std::atomic<std::size_t> step{0};
    std::atomic<std::size_t> area{0};
    std::atomic<std::size_t> row{0};
    std::atomic<std::size_t> col{0};
    std::atomic<std::size_t> steps_before_destroy{0};
  };
  auto res = std::make_shared<result>();

  const bool finished = run_with_timeout(
      [res] {
        auto cfg = base_config();
        cfg.grid_w = 16;
        cfg.grid_h = 12;
        cfg.threads = 2;
        cfg.areas = 3; // область 1 покрывает столбцы j=4..7
        cfg.eps_amp = 0.0;
        cfg.post_area_hook = [](std::size_t step, std::size_t area,
                                std::vector<double>& layer) {
          if (step == 3 && area == 1) {
            layer[2 * 12 + 5] = std::numeric_limits<double>::quiet_NaN();
          }
        };
        {
          bench b{cfg};
          try {
            b.run(100);
          } catch (const numerics_error& e) {
            res->got_error.store(true);
            res->step.store(e.step());
            res->area.store(e.area());
            res->row.store(e.row());
            res->col.store(e.col());
          } catch (...) {
            res->unexpected.store(true);
          }
          res->steps_before_destroy.store(b.steps_done());
        }
        res->destroyed.store(true);
      },
      std::chrono::seconds(10));

  CHECK(finished);
  CHECK(res->destroyed.load());
  CHECK_FALSE(res->unexpected.load());
  CHECK(res->got_error.load());
  CHECK(res->step.load() == 3);
  CHECK(res->area.load() == 1);
  CHECK(res->row.load() == 2);
  CHECK(res->col.load() == 5);
  CHECK(res->steps_before_destroy.load() == 3);
}

TEST_CASE("C8: more areas than threads, more threads than areas and empty "
          "areas do not hang") {
  auto ok = std::make_shared<std::atomic<bool>>(true);
  const bool finished = run_with_timeout(
      [ok] {
        struct scenario {
          std::size_t threads;
          std::size_t areas;
        };
        for (const auto sc :
             {scenario{1, 17}, scenario{8, 1}, scenario{16, 100}}) {
          auto cfg = base_config();
          cfg.grid_w = 32;
          cfg.grid_h = 24;
          cfg.threads = sc.threads;
          cfg.areas = sc.areas;
          cfg.eps_amp = 0.0;
          cfg.initial = periodic_mode;
          bench b{cfg};
          b.run(50);
          if (b.steps_done() != 50 || !all_finite(b.field())) {
            ok->store(false);
          }
        }
      },
      std::chrono::seconds(10));

  CHECK(finished);
  CHECK(ok->load());
}

TEST_CASE("C7: stop + repeat run equals uninterrupted run bit-for-bit") {
  auto cfg = base_config();
  cfg.grid_w = 48;
  cfg.grid_h = 36;
  cfg.threads = 2;
  cfg.areas = 5;
  cfg.eps_amp = 0.0;
  cfg.initial = periodic_mode;

  bench continuous{cfg};
  continuous.run(60);
  const std::vector<double> reference_field = continuous.field();

  bench* self = nullptr;
  auto cfg_stop = cfg;
  cfg_stop.step_hook = [&self](std::size_t step) {
    if (step == 17 && self != nullptr) {
      self->stop();
    }
  };
  bench interrupted{cfg_stop};
  self = &interrupted;
  interrupted.run(100);
  CHECK(interrupted.steps_done() == 17);
  self = nullptr;
  interrupted.run(43);
  CHECK(interrupted.steps_done() == 60);
  CHECK(bitwise_equal(interrupted.field(), reference_field));

  auto reference = oracle::build(48, 36, cfg.rho, cfg.gamma, 2, periodic_mode);
  oracle::advance(reference, 60);
  CHECK(bitwise_equal(interrupted.field(), reference.curr));
  CHECK(bitwise_equal(continuous.field(), reference.curr));
}

TEST_CASE(
    "C6/misconception 9: field and snapshot during active run throw error") {
  struct context {
    std::atomic<bool> field_threw{false};
    std::atomic<bool> snapshot_step_threw{false};
    std::atomic<bool> snapshot_worker_threw{false};
  };
  auto ctx = std::make_shared<context>();
  const auto dir = unique_temp_dir("active_run");

  bench* self = nullptr;
  auto cfg = base_config();
  cfg.grid_w = 32;
  cfg.grid_h = 24;
  cfg.threads = 2;
  cfg.areas = 2;
  cfg.eps_amp = 0.0;
  cfg.post_area_hook = [ctx, &self, dir](std::size_t step, std::size_t area,
                                         std::vector<double>&) {
    if (step == 2 && area == 0 && self != nullptr) {
      try {
        self->snapshot(dir / "worker_frame.bin");
      } catch (const error&) {
        ctx->snapshot_worker_threw.store(true);
      }
    }
  };
  cfg.step_hook = [ctx, &self, dir](std::size_t step) {
    if (step == 2 && self != nullptr) {
      try {
        (void)self->field();
      } catch (const error&) {
        ctx->field_threw.store(true);
      }
      try {
        self->snapshot(dir / "step_frame.bin");
      } catch (const error&) {
        ctx->snapshot_step_threw.store(true);
      }
    }
  };

  bench b{cfg};
  self = &b;
  b.run(3);
  self = nullptr;
  CHECK(ctx->field_threw.load());
  CHECK(ctx->snapshot_step_threw.load());
  CHECK(ctx->snapshot_worker_threw.load());
  CHECK(b.steps_done() == 3);
  std::filesystem::remove_all(dir);
}
