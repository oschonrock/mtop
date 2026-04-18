#include "fmt/base.h"
#include "fmt/chrono.h" // IWYU pragma: keep
#include "fmt/core.h"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <ratio>
#include <string_view>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

#define ALEN(arr) (sizeof(arr) / sizeof((arr)[0]))

using namespace std::string_view_literals;

inline std::string_view ltrim(std::string_view sv) {
  sv.remove_prefix(std::min(sv.find_first_not_of(' '), sv.size()));
  return sv;
}

inline std::string_view nextline(std::string_view sv) {
  sv.remove_prefix(std::min(sv.find_first_of('\n') + 1, sv.size()));
  return sv;
}

inline int qparse_int(std::string_view sv) {
  int val = 0;
  for (const char* p = sv.begin(); p != sv.end() && *p >= '0' && *p <= '9'; ++p)
    val = val * 10 + (*p - '0');
  return val;
}

inline int qparse_int(const char* str) {
  int val = 0;
  for (const char* p = str; *p >= '0' && *p <= '9'; ++p) val = val * 10 + (*p - '0');
  return val;
}

struct proc {
  int pid;
  int pss_kb;
};

std::size_t page_size_kb;
char        buf[4096];

std::string_view read_proc_file(int pid, const char* dirname) {
  char fname[50]; // avoid allocations during format
  auto [out, _] = (pid == 0)
                      ? fmt::format_to_n(fname, ALEN(fname) - 1, "/proc/self/{}", pid)
                      : fmt::format_to_n(fname, ALEN(fname) - 1, "/proc/{}/{}", pid, dirname);
  *out          = '\0'; // manual terminator

  const int fd = open(fname, O_CLOEXEC, O_RDONLY);
  if (fd < 0) return {};
  const ssize_t len = read(fd, buf, ALEN(buf));
  close(fd);
  if (len < 0) return {};
  return {buf, buf + len};
}

int get_pss(int pid) {
  auto bufsv = read_proc_file(pid, "smaps_rollup");
  while (!bufsv.empty()) {
    if (bufsv.starts_with("Pss:")) {
      bufsv.remove_prefix(4);
      bufsv = ltrim(bufsv);
      return qparse_int(bufsv);
    }
    bufsv = nextline(bufsv);
  }
  return 0;
}

std::string get_cmdline(int pid) {
  auto file = read_proc_file(pid, "cmdline");
  // some processes don't split by \0, so we space split as well
  // need to use a sv to spec a set of chars which include a \0
  file = file.substr(0, std::min(file.find_first_of(std::string_view{": \0", 3}), file.size()));
  file.remove_prefix(file.find_last_of('/') + 1);
  return std::string{file};
}

std::vector<proc> get_procs() {
  std::vector<proc> procs;
  procs.reserve(512); // reasonable default?
  DIR*           dir = opendir("/proc");
  struct dirent* ent;                       // NOLINT uninitialized
  while ((ent = readdir(dir)) != nullptr) { // NOLINT not thread-safe
    if (ent->d_type == DT_DIR) {
      if (const char fc = ent->d_name[0]; fc < '0' || fc > '9')
        continue; // all pid directories in /proc should start with a digit
      const int pid = qparse_int(ent->d_name);
      procs.emplace_back(pid, get_pss(pid));
    }
  }
  closedir(dir);
  return procs;
}

void self_mem() {
  const int     fd  = open("/proc/self/statm", O_CLOEXEC, O_RDONLY);
  const ssize_t len = read(fd, buf, ALEN(buf));
  if (len < 0) return;
  std::string_view bufsv{buf, buf + len};
  bufsv.remove_prefix(bufsv.find_first_of(' ') + 1);
  if (std::size_t pages; // NOLINT uninitialized
      std::from_chars(bufsv.data(), bufsv.data() + bufsv.size(), pages)) {
    fmt::println(stderr, "self rss size = {} pages, {} kB", pages, pages * page_size_kb);
  }
}

int main() {
  using clk    = std::chrono::high_resolution_clock;
  page_size_kb = static_cast<std::size_t>(sysconf(_SC_PAGE_SIZE)) / 1024;
  auto start   = clk::now();
  fmt::println(stderr, "self pss size = {} kB", get_pss(0));

  auto procs = get_procs();
  for (const auto& proc: procs) {
    fmt::println("{:10d} {:30s} {:6d}", proc.pid, get_cmdline(proc.pid), proc.pss_kb);
  }
  fmt::print(stderr, "count_pids= {}, sum_pss = {} MB\n", procs.size(),
             std::ranges::fold_left(procs, 0, [](int agg, const proc& p) {
               return agg + p.pss_kb;
             }) / 1024);

  fmt::println(stderr, "elapsed time = {}",
               std::chrono::duration<double, std::milli>{clk::now() - start});
}
