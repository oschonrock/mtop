#include "fmt/chrono.h" // IWYU pragma: keep
#include "fmt/core.h"
#include <charconv>
#include <chrono>
#include <cstddef>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <string>
#include <string_view>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>

#define ARRAY_LENGTH(arr) (sizeof(arr) / sizeof(arr[0]))

inline std::string_view ltrim(std::string_view sv) {
  sv.remove_prefix(std::min(sv.find_first_not_of(' '), sv.size()));
  return sv;
}

inline std::string_view nextline(std::string_view sv) {
  sv.remove_prefix(std::min(sv.find_first_of('\n') + 1, sv.size()));
  return sv;
}

inline std::size_t qparse_int(std::string_view sv) {
  std::size_t val = 0;
  for (const char* p = sv.begin(); p != sv.end() && *p >= '0' && *p <= '9'; ++p)
    val = val * 10 + (*p - '0');
  return val;
}

inline std::size_t qparse_int(const char* str) {
  std::size_t val = 0;
  for (const char* p = str; *p >= '0' && *p <= '9'; ++p) val = val * 10 + (*p - '0');
  return val;
}

std::vector<int> get_pids() {
  std::vector<int> pids;
  pids.reserve(512); // reasonable default?
  DIR*           dir = opendir("/proc");
  struct dirent* ent;                       // NOLINT uninitialized
  while ((ent = readdir(dir)) != nullptr) { // NOLINT not thread-safe
    if (ent->d_type == DT_DIR) {
      if (char fc = ent->d_name[0]; fc < '0' || fc > '9')
        continue; // all pid directories in /proc should start with a digit
      int pid = 0;
      for (const char* p = ent->d_name; *p != '\0'; ++p) pid = pid * 10 + (*p - '0');
      pids.push_back(pid);
    }
  }
  closedir(dir);
  return pids;
}

std::string line;

std::size_t page_size_kb;

void self_mem() {
  std::ifstream smapstream{"/proc/self/statm"};
  while (std::getline(smapstream, line)) {
    std::string_view lsv{line};
    lsv.remove_prefix(lsv.find_first_of(' ') + 1);
    if (std::size_t pages; // NOLINT uninitialized
        std::from_chars(lsv.data(), lsv.data() + lsv.size(), pages)) {
      fmt::println(stderr, "self rss size = {} pages, {} kB", pages, pages * page_size_kb);
    }
    break;
  }
}

char buf[4096];
void self_mem_sm() {
  const int     fd  = open("/proc/self/statm", O_CLOEXEC, O_RDONLY);
  const ssize_t len = read(fd, buf, ARRAY_LENGTH(buf));
  if (len < 0) return;
  std::string_view bufsv{buf, buf + len};
  bufsv.remove_prefix(bufsv.find_first_of(' ') + 1);
  if (std::size_t pages; // NOLINT uninitialized
      std::from_chars(bufsv.data(), bufsv.data() + bufsv.size(), pages)) {
    fmt::println(stderr, "self rss size = {} pages, {} kB", pages, pages * page_size_kb);
  }
}

void self_smaps_sm() {
  const int fd  = open("/proc/self/smaps_rollup", O_CLOEXEC, O_RDONLY);
  ssize_t   len = read(fd, buf, ARRAY_LENGTH(buf));
  if (len < 0) return;
  std::string_view bufsv{buf, buf + len};
  while (bufsv.size() > 0) {
    if (bufsv.starts_with("Pss:")) {
      bufsv.remove_prefix(4);
      bufsv              = ltrim(bufsv);
      std::size_t pss_kb = qparse_int(bufsv);
      fmt::println(stderr, "self pss_kb, {} kB", pss_kb);
      break;
    }
    bufsv = nextline(bufsv);
  }
}

// void sum_pss() {
//   std::size_t pss_sum = 0;
//   for (const auto& direntry: std::filesystem::directory_iterator{"/proc"}) {
//     const auto& pidpath = direntry.path();
//     const auto  file    = pidpath.filename();
//     const char* pid     = file.c_str();
//     if (pid[0] >= '0' && pid[0] <= '9') {
//       std::ifstream smapstream{pidpath / "smaps_rollup"};
//       while (std::getline(smapstream, line)) {
//         if (line.starts_with("Pss:")) {
//           std::string_view lsv{line};
//           lsv = lsv.substr(4, lsv.size() - 4 - 3);
//           lsv = ltrim(lsv);
//           if (std::size_t mem; // NOLINT uninitialized
//               std::from_chars(lsv.data(), lsv.data() + lsv.size(), mem)) {
//             pss_sum += mem;
//           }
//           break;
//         }
//       }
//     }
//   }
//   fmt::println(stderr, "pss_sum= {}", pss_sum);
// }

int main() {
  using clk    = std::chrono::high_resolution_clock;
  page_size_kb = static_cast<std::size_t>(sysconf(_SC_PAGE_SIZE)) / 1024;
  auto start   = clk::now();
  self_mem();
  auto stop = clk::now();
  fmt::println(stderr, "elapsed self_mem() = {}",
               std::chrono::duration<double, std::milli>{stop - start});
  start = clk::now();
  self_mem_sm();
  stop = clk::now();
  fmt::println(stderr, "elapsed self_mem_sm() = {}",
               std::chrono::duration<double, std::milli>{stop - start});

  start = clk::now();
  self_smaps_sm();
  stop = clk::now();
  fmt::println(stderr, "elapsed self_smaps_sm() = {}",
               std::chrono::duration<double, std::milli>{stop - start});

  auto pids = get_pids();
  fmt::print(stderr, "count_pids= {}, sum_pids = {}\n", pids.size(),
             std::ranges::fold_left(pids, {}, std::plus<int>{}));

  // self_mem();

  // fmt::println(stderr, "page_size = {} kB", page_size_kb);
  // sum_pss();

  ;
}
