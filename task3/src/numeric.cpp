#include "detail.hpp"

#include <cmath>

namespace wavebench::detail {

void init_field(std::vector<double>& buffer, std::size_t w, std::size_t h,
                boundary edges, const field_fn& fn) {
  const double x_den = edges == boundary::periodic ? static_cast<double>(w)
                                                   : static_cast<double>(w - 1);
  const double y_den = edges == boundary::periodic ? static_cast<double>(h)
                                                   : static_cast<double>(h - 1);
  for (std::size_t i = 0; i < w; ++i) {
    const double x = static_cast<double>(i) / x_den;
    const std::size_t base = i * h;
    for (std::size_t j = 0; j < h; ++j) {
      const double y = static_cast<double>(j) / y_den;
      buffer[base + j] = fn(x, y);
    }
  }
  if (edges == boundary::clamped) {
    for (std::size_t j = 0; j < h; ++j) {
      buffer[j] = 0.0;
      buffer[(w - 1) * h + j] = 0.0;
    }
    for (std::size_t i = 0; i < w; ++i) {
      buffer[i * h] = 0.0;
      buffer[i * h + (h - 1)] = 0.0;
    }
  }
}

void compute_area(std::vector<double>& next, const std::vector<double>& curr,
                  const std::vector<double>& prev, std::size_t w, std::size_t h,
                  double rho2, double gamma_rho, boundary edges,
                  const area_range& area) {
  for (std::size_t i = 0; i < w; ++i) {
    if (edges == boundary::clamped && (i == 0 || i == w - 1)) {
      continue;
    }
    const std::size_t i_up = edges == boundary::reflecting && i + 1 == w
                                 ? w - 2
                                 : (i + 1 == w ? 0 : i + 1);
    const std::size_t i_down =
        edges == boundary::reflecting && i == 0 ? 1 : (i == 0 ? w - 1 : i - 1);
    const std::size_t row = i * h;
    const std::size_t row_up = i_up * h;
    const std::size_t row_down = i_down * h;
    for (std::size_t j = area.j_begin; j < area.j_end; ++j) {
      if (edges == boundary::clamped && (j == 0 || j == h - 1)) {
        continue;
      }
      std::size_t j_up;
      std::size_t j_down;
      if (edges == boundary::periodic) {
        j_up = (j + 1 == h) ? 0 : j + 1;
        j_down = (j == 0) ? h - 1 : j - 1;
      } else if (edges == boundary::reflecting) {
        j_up = (j + 1 == h) ? h - 2 : j + 1;
        j_down = (j == 0) ? 1 : j - 1;
      } else {
        j_up = j + 1;
        j_down = j - 1;
      }
      const std::size_t idx = row + j;
      const double center = curr[idx];
      const double old = prev[idx];
      const double lap = curr[row_up + j] + curr[row_down + j] +
                         curr[row + j_up] + curr[row + j_down] - 4.0 * center;
      next[idx] = 2.0 * center - old + rho2 * lap - gamma_rho * (center - old);
    }
  }
}

double compute_energy(const std::vector<double>& next,
                      const std::vector<double>& curr,
                      const std::vector<double>& prev, std::size_t w,
                      std::size_t h, double rho, boundary edges) {
  double sum = 0.0;
  const double two_dt = 2.0 * rho;
  for (std::size_t i = 0; i < w; ++i) {
    for (std::size_t j = 0; j < h; ++j) {
      std::size_t ip;
      std::size_t im;
      std::size_t jp;
      std::size_t jm;
      if (edges == boundary::periodic) {
        ip = (i + 1 == w) ? 0 : i + 1;
        im = (i == 0) ? w - 1 : i - 1;
        jp = (j + 1 == h) ? 0 : j + 1;
        jm = (j == 0) ? h - 1 : j - 1;
      } else if (edges == boundary::reflecting) {
        ip = (i + 1 == w) ? w - 2 : i + 1;
        im = (i == 0) ? 1 : i - 1;
        jp = (j + 1 == h) ? h - 2 : j + 1;
        jm = (j == 0) ? 1 : j - 1;
      } else {
        ip = (i + 1 == w) ? w : i + 1;
        im = (i == 0) ? w : i - 1;
        jp = (j + 1 == h) ? h : j + 1;
        jm = (j == 0) ? h : j - 1;
      }
      const std::size_t idx = i * h + j;
      auto at = [&](std::size_t r, std::size_t c) -> double {
        if (r >= w || c >= h) {
          return 0.0;
        }
        return curr[r * h + c];
      };
      const double dux = at(ip, j) - at(im, j);
      const double duy = at(i, jp) - at(i, jm);
      const double v = rho == 0.0 ? 0.0 : (next[idx] - prev[idx]) / two_dt;
      sum += 0.5 * v * v + 0.125 * (dux * dux + duy * duy);
    }
  }
  return sum;
}

} // namespace wavebench::detail
