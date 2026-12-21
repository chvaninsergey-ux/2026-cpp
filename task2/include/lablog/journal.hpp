#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "lablog/detail/fd_guard.hpp"
#include "lablog/format.hpp"

namespace lablog {

// Одноразовый хук инъекции отказа, используемый тестами краха (§6.3).
struct fault_action {
  enum class kind {
    none,
    short_write,   // записать только max_bytes байт записи, затем бросить io_error
    before_fsync,  // записать всю запись, бросить io_error до любого fsync
    after_fsync,   // записать запись, выполнить fsync, затем бросить io_error
  };

  kind type = kind::none;
  std::size_t max_bytes = 0;
};

// Один файл журнала (journal.bin). Владеет дескриптором; все ошибки ввода-вывода
// сообщаются как io_error, повреждение формата — как corrupt_error.
class journal {
 public:
  explicit journal(std::filesystem::path path);
  ~journal() = default;
  journal(const journal&) = delete;
  journal& operator=(const journal&) = delete;
  journal(journal&&) = delete;
  journal& operator=(journal&&) = delete;

  const std::filesystem::path& path() const noexcept { return path_; }

  // Текущий размер файла в байтах (включая заголовок).
  std::uint64_t size() const;
  // Смещение, по которому будет дописана следующая запись.
  std::uint64_t end_offset() const noexcept { return end_; }

  // Дописывает одну запись по end_offset(). Потребляет одноразовый хук отказа,
  // если он задан. Возвращает начальное смещение записи. При ошибке бросает
  // io_error, оставляя частично записанные байты в файле для обрезки при восстановлении.
  std::uint64_t append(const format::payload& p, fault_action& fault);

  // Выполняет fsync файла журнала; sync_count() считает эти вызовы.
  void sync();
  std::size_t sync_count() const noexcept { return sync_count_; }

  // Обрезает файл до offset и выполняет fsync.
  void truncate_to(std::uint64_t offset);

  // Атомарно заменяет содержимое журнала (временный файл -> fsync -> rename ->
  // fsync каталога) и переоткрывает дескриптор.
  void rewrite(const std::vector<std::uint8_t>& bytes);

  // Читает и проверяет одну запись по смещению (для значений, вытесненных из ОЗУ).
  format::payload read_at(std::uint64_t offset) const;

  struct located {
    std::uint64_t offset;
    format::payload data;
  };

  // Проверяет заголовок, проигрывает записи в порядке файла и обрезает
  // оборванный или повреждённый по CRC хвост до границы последней валидной записи.
  std::vector<located> recover();

 private:
  std::filesystem::path path_;
  detail::fd_guard fd_;
  std::uint64_t end_ = 0;
  std::size_t sync_count_ = 0;
};

// Сканирует существующий файл-сводку (summary.bin) с тем же форматом записей.
// Повреждённый/оборванный хвост игнорируется (возвращается валидный префикс); битый заголовок
// бросает исключение.
std::vector<journal::located> scan_file(const std::filesystem::path& path);

// Читает и проверяет одну запись по смещению из произвольного файла.
format::payload read_record_from_file(const std::filesystem::path& path, std::uint64_t offset);

}  // namespace lablog
