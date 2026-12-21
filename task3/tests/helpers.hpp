#pragma once

#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

namespace test_helpers {

inline bool bitwise_equal(const std::vector<double>& a,
                          const std::vector<double>& b) {
  return a.size() == b.size() &&
         (a.empty() ||
          std::memcmp(a.data(), b.data(), a.size() * sizeof(double)) == 0);
}

inline bool all_finite(const std::vector<double>& values) {
  for (double v : values) {
    if (!std::isfinite(v)) {
      return false;
    }
  }
  return true;
}

inline double max_abs(const std::vector<double>& values) {
  double result = 0.0;
  for (double v : values) {
    const double magnitude = std::fabs(v);
    if (magnitude > result) {
      result = magnitude;
    }
  }
  return result;
}

inline std::filesystem::path unique_temp_dir(const std::string& name) {
  static std::atomic<unsigned> counter{0};
  const auto id = counter.fetch_add(1);
  const auto dir = std::filesystem::temp_directory_path() /
                   ("wavebench_" + std::to_string(::getpid()) + "_" + name +
                    "_" + std::to_string(id));
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  return dir;
}

// Запускает fn в отдельном отсоединённом потоке с таймаутом. Возвращает false
// при таймауте. Исключения из fn перебрасываются в вызывающем потоке.
inline bool run_with_timeout(const std::function<void()>& fn,
                             std::chrono::milliseconds limit) {
  struct state {
    std::mutex mutex;
    std::condition_variable cv;
    bool done = false;
    std::exception_ptr exception;
  };
  auto shared = std::make_shared<state>();
  std::thread runner([shared, fn]() {
    try {
      fn();
    } catch (...) {
      std::lock_guard<std::mutex> lock(shared->mutex);
      shared->exception = std::current_exception();
    }
    {
      std::lock_guard<std::mutex> lock(shared->mutex);
      shared->done = true;
    }
    shared->cv.notify_all();
  });
  runner.detach();
  std::unique_lock<std::mutex> lock(shared->mutex);
  if (!shared->cv.wait_for(lock, limit, [&] { return shared->done; })) {
    return false;
  }
  auto exception = shared->exception;
  lock.unlock();
  if (exception) {
    std::rethrow_exception(exception);
  }
  return true;
}

} // namespace test_helpers
