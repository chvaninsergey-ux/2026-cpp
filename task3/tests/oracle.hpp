#pragma once

#include <cstddef>
#include <functional>
#include <vector>

namespace oracle {

struct state {
  std::size_t w = 0;
  std::size_t h = 0;
  double rho = 0.0;
  double gamma = 0.0;
  double rho2 = 0.0;
  double gamma_rho = 0.0;
  int edges = 2;            // 0 — заделка, 1 — отражение, 2 — периодика
  std::vector<double> curr; // u^n
  std::vector<double> prev; // u^{n-1}
  std::size_t steps_done = 0;
};

state build(std::size_t w, std::size_t h, double rho, double gamma, int edges,
            const std::function<double(double, double)>& initial,
            const std::function<double(double, double)>& initial_prev = {});

void step(state& s);
void advance(state& s, std::size_t steps);
double max_abs(const state& s);
double energy(const state& s);

} // namespace oracle
