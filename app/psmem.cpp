#include "ankerl/unordered_dense.h"
#include "fmt/base.h"
#include "fmt/chrono.h" // IWYU pragma: keep
#include "fmt/core.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <ratio>
#include <stdexcept>
#include <string_view>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

#define ARRLEN(arr) (sizeof(arr) / sizeof((arr)[0]))

inline bool is_digit(char c) {
  return c >= '0' && c <= '9';
}  

inline bool is_hexdigit(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z');
}  

inline bool is_uppercase(char c) {
  return c >= 'A' && c <= 'Z';
}  

inline std::string_view ltrim(std::string_view sv) {
  sv.remove_prefix(std::min(sv.find_first_not_of(' '), sv.size()));
  return sv;
}

inline std::string_view nextline(std::string_view sv) {
  sv.remove_prefix(std::min(sv.find_first_of('\n') + 1, sv.size()));
  return sv;
}

// a null terminator is not required in `sv`
// parsing will stop, without error, as soon as non-digits are encountered
// if no digits are found, zero is returned
// negatives are not supported
inline std::size_t qparse(std::string_view sv) {
  int val = 0;
  for (const char* p = sv.begin(); p != sv.end() && *p >= '0' && *p <= '9'; ++p)
    val = val * 10 + (*p - '0');
  return val;
}

// `str` must have a null terminator
// parsing will stop, without error, as soon as non-digits are encountered
// if no digits are found, zero is returned
// negatives are not supported
inline std::size_t qparse(const char* str) {
  int val = 0;
  for (const char* p = str; *p >= '0' && *p <= '9'; ++p) val = val * 10 + (*p - '0');
  return val;
}

struct proc {
  std::string exe;
  int         pid;

  std::uint32_t pss_kb = 0;

  std::uint32_t private_kb         = 0;
  std::uint32_t private_hugetlb_kb = 0;

  std::uint32_t shared_kb          = 0;
  std::uint32_t shared_huge_tlb_kb = 0;

  std::uint32_t swap_kb     = 0;
  std::uint32_t swap_pss_kb = 0;

  std::uint32_t proc_count = 1;

  proc(std::string exe_, int pid_) : exe{std::move(exe_)}, pid{pid_} {};

  proc& operator+=(const proc& other) {
    pss_kb += other.pss_kb;
    if (other.proc_count != 1) throw std::runtime_error("should not be combining groups");
    proc_count++;
    return *this;
  }
};

std::size_t page_size_kb;
char        filebuf[4096];

const char* proc_fname(std::size_t pid, std::string_view dirname, std::span<char> buf) {
  auto [out, size] =
      (pid == 0) ? fmt::format_to_n(buf.begin(), buf.size() - 1, "/proc/self/{}", dirname)
                 : fmt::format_to_n(buf.begin(), buf.size() - 1, "/proc/{}/{}", pid, dirname);
  if (size > buf.size() - 1)
    return nullptr; // bail out if it didn't fit, because it won't work anyway
  *out = '\0'; // manual terminator, now that we know there was space and we left extra char for it
  return buf.data();
}

std::string_view read_proc_file(std::size_t pid, std::string_view dirname) {
  char fn[50]; // avoid allocations during format
  if (!proc_fname(pid, dirname, {fn, fn + ARRLEN(fn)})) return {};
  const int fd = open(fn, O_CLOEXEC, O_RDONLY);
  if (fd < 0) return {};
  const ssize_t len = read(fd, filebuf, ARRLEN(filebuf));
  close(fd);
  if (len < 0) return {};
  return {filebuf, filebuf + len};
}

// compile time hasing
constexpr std::uint32_t fnv1a(std::string_view s) {
  std::uint32_t hash = 2166136261U;
  for (char c: s) {
    hash ^= static_cast<uint8_t>(c);
    hash *= 16777619U;
  }
  return hash;
}

std::size_t parse_smaps(proc& pr) {
  auto file = read_proc_file(pr.pid, "smaps_rollup");

  while (!file.empty()) {
    if (!is_uppercase(file[0])) {
      file = nextline(file); // invalid line (eg the first)
      continue;
    }
    auto colon = file.find(':');
    auto key   = file.substr(0, colon);
    auto vstr  = ltrim(file.substr(colon + 1)); // only parse in selected switch/cases below

    switch (fnv1a(key)) {
      // cases are listed in order that the 6.19.12 kernel lists them
    case fnv1a("Rss"):
      break; // ignore not useful to us, because it includes video card mem etc
    case fnv1a("Pss"):
      pr.pss_kb = qparse(vstr);
      break;
    case fnv1a("Pss_Dirty"):
    case fnv1a("Pss_Anon"):
    case fnv1a("Pss_File"):
    case fnv1a("Pss_Shmem"):
      break; // ignore, included in PSS
    case fnv1a("Shared_Clean"):
    case fnv1a("Shared_Dirty"):
      pr.shared_kb += qparse(vstr); // NB should be 2 lines so +=
      break;
    case fnv1a("Private_Clean"):
    case fnv1a("Private_Dirty"):
      pr.private_kb += qparse(vstr); // NB should be 2 lines so +=
      break;
    case fnv1a("Referenced"):
    case fnv1a("Anonymous"):
    case fnv1a("KSM"):
    case fnv1a("LazyFree"):
    case fnv1a("AnonHugePages"):
    case fnv1a("ShmemPmdMapped"):
    case fnv1a("FilePmdMapped"):
      break; // ignore, not interested
    case fnv1a("Shared_Hugetlb"):
      pr.shared_huge_tlb_kb = qparse(vstr);
      break;
    case fnv1a("Private_Hugetlb"):
      pr.private_hugetlb_kb = qparse(vstr);
      break;
    case fnv1a("Swap"):
      pr.swap_kb = qparse(vstr);
      break;
    case fnv1a("SwapPss"):
      pr.swap_pss_kb = qparse(vstr);
      break;
    case fnv1a("Locked"):
      break; // ignore, not interested
    default:
      throw std::runtime_error(
          fmt::format("unknown illegal smaps entry: {} for process {} ({})", file, pr.exe, pr.pid));
    }
    file = nextline(file);
  }
  return 0;
}

std::string get_cmdline(std::size_t pid) {
  auto file = read_proc_file(pid, "cmdline");
  // some processes don't split by \0, so we space split as well
  // need to use a sv to specify a set of chars which include a \0
  file = file.substr(0, std::min(file.find_first_of(std::string_view{": \0", 3}), file.size()));
  file.remove_prefix(file.find_last_of('/') + 1);
  return std::string{file};
}

std::string get_exe(std::size_t pid) {
  char fn[50];
  char exe[200];
  if (!proc_fname(pid, "exe", {fn, fn + ARRLEN(fn)})) return {};
  auto ln_size = readlink(fn, exe, ARRLEN(exe) - 1);
  if (ln_size < 0) return {};
  exe[ln_size] = '\0';
  return {basename(exe)}; // NOLINT not thread safe
}

std::vector<proc> get_procs() {
  std::vector<proc> procs;
  procs.reserve(512); // reasonable default?
  DIR*           dir = opendir("/proc");
  struct dirent* entry;                       // NOLINT uninitialized
  while ((entry = readdir(dir)) != nullptr) { // NOLINT not thread-safe
    if (entry->d_type == DT_DIR) {
      if (const char fc = entry->d_name[0]; fc < '0' || fc > '9')
        continue; // all pid directories in /proc should start with a digit

      const auto  pid = qparse(entry->d_name);
      std::string exe = get_exe(pid);
      if (exe.empty()) continue; // kernel thread or deleted process
      auto& proc = procs.emplace_back(std::move(exe), pid);
      parse_smaps(proc);
    }
  }
  closedir(dir);
  return procs;
}

std::size_t get_rss(int pid) {
  auto bufsv = read_proc_file(pid, "smaps_statm");
  bufsv.remove_prefix(bufsv.find_first_of(' ') + 1);
  return qparse(bufsv);
}

int main() {
  using clk    = std::chrono::high_resolution_clock;
  page_size_kb = static_cast<std::size_t>(sysconf(_SC_PAGE_SIZE)) / 1024;
  auto start   = clk::now();
  // fmt::println(stderr, "self pss size = {} kB", get_pss(0));

  auto procs = get_procs();

  auto map = ankerl::unordered_dense::map<std::string, proc>{};

  for (const auto& proc: procs) {
    auto [it, inserted] = map.try_emplace(proc.exe, proc);
    if (!inserted) it->second += proc;

    fmt::println(stderr, "{:10d} {:30s} {:30s} {:8d} {:8d} {:8d} {:8d} {:8d} {:8d} {:8d}", proc.pid,
                 proc.exe, get_cmdline(proc.pid), proc.pss_kb, proc.private_kb,
                 proc.private_hugetlb_kb, proc.shared_kb, proc.shared_huge_tlb_kb, proc.swap_kb,
                 proc.swap_pss_kb);
  }
  fmt::print(stderr, "count_pids= {}, sum_pss = {} MB\n", procs.size(),
             std::ranges::fold_left(procs, 0, [](int agg, const proc& p) {
               return agg + p.pss_kb;
             }) / 1024);

  for (const auto& [key, proc_gr]: map) {
    fmt::println(stderr, "{:10d} {:30s} ({}) {:8d}", proc_gr.pid, proc_gr.exe, proc_gr.proc_count,
                 proc_gr.pss_kb / proc_gr.proc_count);
  }
  fmt::print(stderr, "count_pids= {}, sum_pss = {} MB\n", map.size(),
             std::ranges::fold_left(map, 0, [](int agg, const auto& pair) {
               return agg + (pair.second.pss_kb / pair.second.proc_count);
             }) / 1024);

  fmt::println(stderr, "elapsed time = {}",
               std::chrono::duration<double, std::milli>{clk::now() - start});
}
