#pragma once

#include "fmt/base.h"
#include "fmt/core.h"

#include <cstdint>
#include <optional>
#include <posix_regex.hpp>
#include <string>
#include <sys/types.h>
#include <utility>
#include <vector>

// global: neeeds to be initialised at runtime
extern std::uint32_t page_size_kb;

struct proc {
  std::string exe;
  std::string cmdline;
  int         pid;

  std::uint32_t priv = 0;

  std::uint32_t shared      = 0;
  std::uint32_t shared_huge = 0;

  std::uint32_t swap = 0;

  std::uint32_t proc_count = 1;

  proc(std::string exe_, int pid_) : exe{std::move(exe_)}, pid{pid_} {};

  [[nodiscard]] std::uint32_t total_ram() const { return priv + shared; }

  proc& operator+=(const proc& other) {
    priv += other.priv;
    shared += other.shared;
    shared_huge += other.shared_huge;
    swap += other.swap;
    ;
    if (other.proc_count != 1)
      fmt::println(stderr, "Warning: Should not be combining groups: {} ({})", other.exe,
                   other.pid);
    proc_count++;
    return *this;
  }
};

std::vector<proc> get_procs(const std::optional<posix_regex>& maybe_pattern, pid_t pid_filter,
                            bool display_cmdline);
