#pragma once

#include "wavebench/wavebench.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace wavebench::detail {

struct area_range {
  std::size_t j_begin = 0;
  std::size_t j_end = 0;
};

config resolve_config(config cfg);
std::vector<area_range> make_stripes(std::size_t rows, std::size_t areas);
std::size_t resolve_threads(std::size_t requested);
std::string frame_filename(std::size_t step);

void init_field(std::vector<double>& buffer, std::size_t w, std::size_t h,
                boundary edges, const field_fn& fn);

void compute_area(std::vector<double>& next, const std::vector<double>& curr,
                  const std::vector<double>& prev, std::size_t w, std::size_t h,
                  double rho2, double gamma_rho, boundary edges,
                  const area_range& area);

double compute_energy(const std::vector<double>& next,
                      const std::vector<double>& curr,
                      const std::vector<double>& prev, std::size_t w,
                      std::size_t h, double rho, boundary edges);

void write_frame_file(const std::filesystem::path& file, std::uint32_t width,
                      std::uint32_t height, std::uint32_t step,
                      const std::vector<double>& data);

} // namespace wavebench::detail
