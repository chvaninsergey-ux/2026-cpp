#include "posix.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <system_error>

#include "lablog/error.hpp"

namespace lablog::detail {

fd_guard::~fd_guard() { reset(); }

fd_guard::fd_guard(fd_guard&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }

fd_guard& fd_guard::operator=(fd_guard&& other) noexcept {
  if (this != &other) {
    reset();
    fd_ = other.fd_;
    other.fd_ = -1;
  }
  return *this;
}

int fd_guard::release() noexcept {
  const int fd = fd_;
  fd_ = -1;
  return fd;
}

void fd_guard::reset(int fd) noexcept {
  if (fd_ >= 0) {
    ::close(fd_);
  }
  fd_ = fd;
}

void throw_io(const std::string& what, int err) { throw io_error(what, err); }

fd_guard open_file(const std::filesystem::path& path, int flags, int mode) {
  int fd;
  do {
    fd = ::open(path.c_str(), flags | O_CLOEXEC, static_cast<mode_t>(mode & 07777));
  } while (fd < 0 && errno == EINTR);
  if (fd < 0) {
    throw_io("cannot open " + path.string(), errno);
  }
  return fd_guard(fd);
}

void write_all_at(int fd, const std::uint8_t* data, std::size_t size, std::uint64_t offset) {
  std::size_t done = 0;
  while (done < size) {
    const ssize_t n = ::pwrite(fd, data + done, size - done,
                               static_cast<off_t>(offset + static_cast<std::uint64_t>(done)));
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      throw_io("pwrite failed", errno);
    }
    if (n == 0) {
      throw_io("pwrite wrote no bytes", EIO);
    }
    done += static_cast<std::size_t>(n);
  }
}

void read_exact_at(int fd, std::uint8_t* dst, std::size_t size, std::uint64_t offset) {
  std::size_t done = 0;
  while (done < size) {
    const ssize_t n = ::pread(fd, dst + done, size - done,
                              static_cast<off_t>(offset + static_cast<std::uint64_t>(done)));
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      throw_io("pread failed", errno);
    }
    if (n == 0) {
      throw_io("unexpected end of file", EIO);
    }
    done += static_cast<std::size_t>(n);
  }
}

void fsync_fd(int fd) {
  int rc;
  do {
    rc = ::fsync(fd);
  } while (rc < 0 && errno == EINTR);
  if (rc < 0) {
    throw_io("fsync failed", errno);
  }
}

void truncate_fd(int fd, std::uint64_t size) {
  int rc;
  do {
    rc = ::ftruncate(fd, static_cast<off_t>(size));
  } while (rc < 0 && errno == EINTR);
  if (rc < 0) {
    throw_io("ftruncate failed", errno);
  }
}

std::uint64_t fd_size(int fd) {
  struct stat st{};
  if (::fstat(fd, &st) < 0) {
    throw_io("fstat failed", errno);
  }
  return static_cast<std::uint64_t>(st.st_size);
}

void fsync_directory(const std::filesystem::path& dir) {
  const std::filesystem::path target = dir.empty() ? std::filesystem::path(".") : dir;
  fd_guard fd = open_file(target, O_RDONLY | O_DIRECTORY);
  fsync_fd(fd.get());
}

void rename_path(const std::filesystem::path& from, const std::filesystem::path& to) {
  if (::rename(from.c_str(), to.c_str()) < 0) {
    throw_io("rename " + from.string() + " -> " + to.string(), errno);
  }
}

void write_file_atomic(const std::filesystem::path& target, const std::uint8_t* data,
                       std::size_t size) {
  std::filesystem::path temp = target;
  temp += ".tmp";
  try {
    fd_guard fd = open_file(temp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    write_all_at(fd.get(), data, size, 0);
    fsync_fd(fd.get());
    fd.reset();
    rename_path(temp, target);
    fsync_directory(target.parent_path());
  } catch (...) {
    std::error_code ec;
    std::filesystem::remove(temp, ec);
    throw;
  }
}

}  // namespace lablog::detail
