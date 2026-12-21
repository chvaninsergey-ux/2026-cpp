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
  clamped,    // T = 0: u = 0 на границе, граничные узлы не обновляются
  reflecting, // T = 1: зеркальные фиктивные узлы, du/dn = 0
  periodic    // T = 2: тор
};

struct config {
  std::size_t grid_w = 256;
  std::size_t grid_h = 256;
  double rho = 0.5;

  // Вариант H = 1: gamma = 0.05 * (1 + (8 mod 4)) = 0.05.
  double gamma = 0.05;

  field_fn initial;
  field_fn initial_prev;

  // Вариант T = 2.
  boundary edges = boundary::periodic;

  // Вариант W = 1: 0 означает clamp(hardware_concurrency, 2, 16).
  std::size_t threads = 0;

  // Вариант G = 0: горизонтальные полосы. 0 означает равно числу потоков.
  std::size_t areas = 0;

  // Вариант S = 1: останов после шага, когда max|u| < eps_amp.
  // 0 отключает критерий по амплитуде.
  double eps_amp = 1e-6;

  // Вариант K = 32: автоматические снимки каждые snapshot_every шагов.
  // Автоматические снимки пишутся, только если snapshot_dir не пуст.
  std::filesystem::path snapshot_dir;
  std::size_t snapshot_every = 32;

  // Необязательный профиль E^n (по умолчанию выключен, так как требует
  // одного прохода по сетке на каждый шаг).
  bool record_energy = false;

  // Тестовые хуки. post_area_hook вызывается рабочим потоком после вычисления
  // области нового слоя (слой хранится построчно, индекс = i * grid_h + j).
  // step — номер завершённого шага (с 1). Хуки не должны бросать исключения
  // и должны изменять только ячейки, принадлежащие данной области.
  std::function<void(std::size_t step, std::size_t area,
                     std::vector<double>& layer)>
      post_area_hook;

  // Вызывается координатором после фиксации шага, до решения об останове.
  // Не должен бросать исключения.
  std::function<void(std::size_t step)> step_hook;
};

struct frame {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint32_t step = 0;
  std::vector<double> data;
};

// Читает кадр WBCH v1. Бросает wavebench::error при неверной магии, версии,
// обрезанном файле или несовпадении размеров.
frame read_frame(const std::filesystem::path& file);

class bench {
public:
  explicit bench(config cfg);
  ~bench();

  bench(const bench&) = delete;
  bench& operator=(const bench&) = delete;
  bench(bench&&) = delete;
  bench& operator=(bench&&) = delete;

  // Выполняет не более max_steps дополнительных шагов от текущего кадра.
  // config_error не бросает никогда (валидация в конструкторе); бросает
  // error при нарушении доступа, numerics_error при NaN/Inf.
  void run(std::size_t max_steps);

  // Кооперативный останов: текущий шаг доводится до конца, затем run()
  // возвращает управление.
  void stop() noexcept;

  // Доступно только когда run() не активен; иначе бросает error.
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
