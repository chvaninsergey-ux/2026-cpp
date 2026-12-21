#include "oracle.hpp"

#include <cmath>
#include <utility>

namespace oracle {

namespace {

std::vector<double>
make_layer(std::size_t w, std::size_t h, int edges,
           const std::function<double(double, double)>& fn) {
  std::vector<double> layer(w * h, 0.0);
  const double x_den =
      edges == 2 ? static_cast<double>(w) : static_cast<double>(w - 1);
  const double y_den =
      edges == 2 ? static_cast<double>(h) : static_cast<double>(h - 1);
  for (std::size_t i = 0; i < w; ++i) {
    for (std::size_t j = 0; j < h; ++j) {
      layer[i * h + j] =
          fn(static_cast<double>(i) / x_den, static_cast<double>(j) / y_den);
    }
  }
  if (edges == 0) {
    for (std::size_t j = 0; j < h; ++j) {
      layer[j] = 0.0;
      layer[(w - 1) * h + j] = 0.0;
    }
    for (std::size_t i = 0; i < w; ++i) {
      layer[i * h] = 0.0;
      layer[i * h + (h - 1)] = 0.0;
    }
  }
  return layer;
}

} // namespace

state build(std::size_t w, std::size_t h, double rho, double gamma, int edges,
            const std::function<double(double, double)>& initial,
            const std::function<double(double, double)>& initial_prev) {
  state s;
  s.w = w;
  s.h = h;
  s.rho = rho;
  s.gamma = gamma;
  s.rho2 = rho * rho;
  s.gamma_rho = gamma * rho;
  s.edges = edges;
  s.curr = make_layer(w, h, edges, initial);
  if (initial_prev) {
    s.prev = make_layer(w, h, edges, initial_prev);
  } else {
    s.prev = s.curr;
  }
  return s;
}

void step(state& s) {
  std::vector<double> next(s.w * s.h, 0.0);
  for (std::size_t i = 0; i < s.w; ++i) {
    if (s.edges == 0 && (i == 0 || i == s.w - 1)) {
      continue;
    }
    const std::size_t i_up =
        s.edges == 1 && i + 1 == s.w ? s.w - 2 : (i + 1 == s.w ? 0 : i + 1);
    const std::size_t i_down =
        s.edges == 1 && i == 0 ? 1 : (i == 0 ? s.w - 1 : i - 1);
    const std::size_t row = i * s.h;
    const std::size_t row_up = i_up * s.h;
    const std::size_t row_down = i_down * s.h;
    for (std::size_t j = 0; j < s.h; ++j) {
      if (s.edges == 0 && (j == 0 || j == s.h - 1)) {
        continue;
      }
      std::size_t j_up;
      std::size_t j_down;
      if (s.edges == 2) {
        j_up = (j + 1 == s.h) ? 0 : j + 1;
        j_down = (j == 0) ? s.h - 1 : j - 1;
      } else if (s.edges == 1) {
        j_up = (j + 1 == s.h) ? s.h - 2 : j + 1;
        j_down = (j == 0) ? 1 : j - 1;
      } else {
        j_up = j + 1;
        j_down = j - 1;
      }
      const std::size_t idx = row + j;
      const double center = s.curr[idx];
      const double old = s.prev[idx];
      const double lap = s.curr[row_up + j] + s.curr[row_down + j] +
                         s.curr[row + j_up] + s.curr[row + j_down] -
                         4.0 * center;
      next[idx] =
          2.0 * center - old + s.rho2 * lap - s.gamma_rho * (center - old);
    }
  }
  s.prev = std::move(s.curr);
  s.curr = std::move(next);
  ++s.steps_done;
}

void advance(state& s, std::size_t steps) {
  for (std::size_t k = 0; k < steps; ++k) {
    step(s);
  }
}

double max_abs(const state& s) {
  double result = 0.0;
  for (double value : s.curr) {
    const double magnitude = std::fabs(value);
    if (magnitude > result) {
      result = magnitude;
    }
  }
  return result;
}

double energy(const state& s) {
  state next_state = s;
  step(next_state);
  double sum = 0.0;
  const double two_dt = 2.0 * s.rho;
  for (std::size_t i = 0; i < s.w; ++i) {
    for (std::size_t j = 0; j < s.h; ++j) {
      std::size_t ip;
      std::size_t im;
      std::size_t jp;
      std::size_t jm;
      if (s.edges == 2) {
        ip = (i + 1 == s.w) ? 0 : i + 1;
        im = (i == 0) ? s.w - 1 : i - 1;
        jp = (j + 1 == s.h) ? 0 : j + 1;
        jm = (j == 0) ? s.h - 1 : j - 1;
      } else if (s.edges == 1) {
        ip = (i + 1 == s.w) ? s.w - 2 : i + 1;
        im = (i == 0) ? 1 : i - 1;
        jp = (j + 1 == s.h) ? s.h - 2 : j + 1;
        jm = (j == 0) ? 1 : j - 1;
      } else {
        ip = (i + 1 == s.w) ? s.w : i + 1;
        im = (i == 0) ? s.w : i - 1;
        jp = (j + 1 == s.h) ? s.h : j + 1;
        jm = (j == 0) ? s.h : j - 1;
      }
      auto at = [&](std::size_t r, std::size_t c) -> double {
        if (r >= s.w || c >= s.h) {
          return 0.0;
        }
        return s.curr[r * s.h + c];
      };
      const double dux = at(ip, j) - at(im, j);
      const double duy = at(i, jp) - at(i, jm);
      const std::size_t idx = i * s.h + j;
      const double v = (next_state.curr[idx] - s.prev[idx]) / two_dt;
      sum += 0.5 * v * v + 0.125 * (dux * dux + duy * duy);
    }
  }
  return sum;
}

} // namespace oracle
