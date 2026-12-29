#include "Link.h"
#include <new>
#include <cstdio>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace VibeVolt::Bridge {
Mapping::Mapping() noexcept {
#ifdef _WIN32
  const auto pid = static_cast<unsigned long>(GetCurrentProcessId());
  std::snprintf(name_, sizeof(name_), "Local\\VibeVolt.Audio.v4.%lu", pid);
  char guard[96];
  std::snprintf(guard, sizeof(guard), "Local\\VibeVolt.Init.v4.%lu", pid);
  HANDLE mutex = CreateMutexA(nullptr, FALSE, guard);
  if (!mutex) return;
  const auto wait = WaitForSingleObject(mutex, 2000);
  if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED) {
    handle_ = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                 static_cast<DWORD>(sizeof(Bank)), name_);
    const bool fresh = GetLastError() != ERROR_ALREADY_EXISTS;
    if (handle_) {
      void* mem = MapViewOfFile(handle_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Bank));
      if (mem) bank_ = fresh ? new(mem) Bank{} : static_cast<Bank*>(mem);
    }
    ReleaseMutex(mutex);
  }
  CloseHandle(mutex);
#else
  char lockPath[96];
  std::snprintf(lockPath, sizeof(lockPath), "/tmp/vv4-%u-%u.lock", unsigned(getuid()), unsigned(getpid()));
  const int lockFd = open(lockPath, O_CREAT | O_RDWR, 0600);
  if (lockFd >= 0) (void)flock(lockFd, LOCK_EX);

  std::snprintf(name_, sizeof(name_), "/vv4-%u-%u", unsigned(getuid()), unsigned(getpid()));
  const int fd = shm_open(name_, O_CREAT | O_RDWR, 0600);
  if (fd >= 0) {
    struct stat st{};
    if (fstat(fd, &st) == 0 && st.st_uid == getuid() &&
        (st.st_size == sizeof(Bank) || (!st.st_size && !ftruncate(fd, sizeof(Bank))))) {
      void* mem = mmap(nullptr, sizeof(Bank), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
      if (mem != MAP_FAILED) {
        bank_ = !st.st_size ? new(mem) Bank{} : static_cast<Bank*>(mem);
        bank_->users.fetch_add(1);
      }
    }
    close(fd);
  }
  if (lockFd >= 0) {
    (void)flock(lockFd, LOCK_UN);
    close(lockFd);
  }
#endif
}

Mapping::~Mapping() {
#ifdef _WIN32
  if (bank_) UnmapViewOfFile(bank_);
  if (handle_) CloseHandle(handle_);
#else
  if (bank_) {
    char lockPath[96];
    std::snprintf(lockPath, sizeof(lockPath), "/tmp/vv4-%u-%u.lock", unsigned(getuid()), unsigned(getpid()));
    const int lockFd = open(lockPath, O_CREAT | O_RDWR, 0600);
    if (lockFd >= 0) (void)flock(lockFd, LOCK_EX);
    if (bank_->users.fetch_sub(1) == 1) {
      shm_unlink(name_);
    }
    munmap(bank_, sizeof(Bank));
    if (lockFd >= 0) {
      (void)flock(lockFd, LOCK_UN);
      close(lockFd);
    }
  }
#endif
}
} // namespace VibeVolt::Bridge
