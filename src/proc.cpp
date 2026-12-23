#include "proc.hpp"
#include "fmt/base.h"
#include "posix_regex.hpp"
#include <algorithm>
#include <csignal> // IWYU pragma: keep
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <iterator>
#include <linux/limits.h>
#include <optional>
#include <span>
#include <stdio.h> // NOLINT for ssize
#include <string>
#include <string_view>
#include <sys/types.h>
#include <unistd.h>
#include <utility>
#include <vector>

// global: neeeds to be initialised at runtime
std::uint32_t page_size_kb;

static bool is_uppercase(char c) { return c >= 'A' && c <= 'Z'; }

static std::string_view ltrim(std::string_view sv) {
  sv.remove_prefix(std::min(sv.find_first_not_of(' '), sv.size()));
  return sv;
}

static std::string_view nextline(std::string_view sv) {
  sv.remove_prefix(std::min(sv.find_first_of('\n') + 1, sv.size()));
  return sv;
}

// a null terminator is not required in `sv`
// parsing will stop, without error, as soon as non-digits are encountered
// if no digits are found, zero is returned
// negatives are not supported
static std::uint32_t qparse(std::string_view sv) {
  std::uint32_t val = 0;
  for (const char* p = sv.begin(); p != sv.end() && *p >= '0' && *p <= '9'; ++p)
    val = val * 10 + (*p - '0');
  return val;
}

// as per qparse(string_view), but
// `str` must have a null terminator
static std::uint32_t qparse(const char* str) {
  std::uint32_t val = 0;
  for (const char* p = str; *p >= '0' && *p <= '9'; ++p) val = val * 10 + (*p - '0');
  return val;
}

static char filebuf[4096];

static const char* proc_fname(std::size_t pid, std::string_view dirname, std::span<char> buf) {
  auto [out, size] =
      (pid == 0) ? fmt::format_to_n(buf.begin(), buf.size() - 1, "/proc/self/{}", dirname)
                 : fmt::format_to_n(buf.begin(), buf.size() - 1, "/proc/{}/{}", pid, dirname);
  if (size > buf.size() - 1)
    return nullptr; // bail out if it didn't fit, because it won't work anyway
  *out = '\0'; // manual terminator, now that we know there was space and we left extra char for it
  return buf.data();
}

static std::string_view read_proc_file(std::size_t pid, std::string_view dirname) {
  char fn[50]; // avoid allocations during format
  if (!proc_fname(pid, dirname, fn)) return {};
  const int fd = open(fn, O_CLOEXEC | O_RDONLY);
  if (fd < 0) return {};
  const ssize_t len = read(fd, filebuf, std::size(filebuf));
  close(fd);
  if (len < 0) return {};
  return {filebuf, filebuf + len};
}

// compile time hashing
static constexpr std::uint32_t fnv1a(std::string_view s) {
  std::uint32_t hash = 2166136261U;
  for (const char c: s) {
    hash ^= static_cast<uint8_t>(c);
    hash *= 16777619U;
  }
  return hash;
}

static bool parse_smaps(proc& pr) {
  auto file = read_proc_file(pr.pid, "smaps_rollup"); // expensive, kernel has to walk memory maps
  if (file.empty()) return false;

  std::uint32_t private_huge_kb = 0;
  std::uint32_t pss_kb          = 0;

  while (!file.empty()) {
    if (!is_uppercase(file[0])) {
      file = nextline(file); // invalid line (eg the first)
      continue;
    }
    auto colon = file.find(':');
    if (colon == std::string_view::npos) {
      file = nextline(file); // invalid line (eg the first)
      continue;
    }
    auto key = file.substr(0, colon);
    auto val = ltrim(file.substr(colon + 1)); // only parse in selected switch/cases below

    switch (fnv1a(key)) {
      // cases are listed in order that the 6.19.12 kernel lists them
    case fnv1a("Rss"):
      break; // ignore not useful to us, because it includes video card mem etc
    case fnv1a("Pss"):
      pss_kb = qparse(val);
      break;
    case fnv1a("Pss_Dirty"):
    case fnv1a("Pss_Anon"):
    case fnv1a("Pss_File"):
    case fnv1a("Pss_Shmem"):
      // ignore, included in PSS
    case fnv1a("Shared_Clean"):
    case fnv1a("Shared_Dirty"):
      // pr.shared_kb += qparse(val); // NB should be 2 lines so +=
      // don't collect this anymore, because we always `have_pss` so will use below
      break;
    case fnv1a("Private_Clean"):
    case fnv1a("Private_Dirty"):
      pr.priv += qparse(val); // NB should be 2 lines so +=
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
      pr.shared_huge = qparse(val);
      break;
    case fnv1a("Private_Hugetlb"):
      private_huge_kb = qparse(val);
      break;
    case fnv1a("Swap"):
      // pr.swap_kb = qparse(val);
      // don't collect this anymore because we always `have_swap_pss` and just use that
      break;
    case fnv1a("SwapPss"):
      pr.swap = qparse(val);
      break;
    case fnv1a("Locked"):
      break; // ignore, not interested
    default:
      fmt::println(stderr, "Warning: Unknown illegal smaps entry: '{}' for process {} ({})", key,
                   pr.exe, pr.pid);
    }
    file = nextline(file);
  }
  pr.shared = (pss_kb > pr.priv) ? (pss_kb - pr.priv) : 0; // prevent erroneous negatives
  pr.priv += private_huge_kb; // add after because pss does not a/c for huge pages
  return true;  
}

static std::string get_cmdline(std::size_t pid) {
  auto file = std::string{read_proc_file(pid, "cmdline")};
  if (file.empty()) return file;
  std::ranges::replace(file, '\0', ' '); // rejoin the args with spaces
  if (file.back() == ' ') file.pop_back(); // remove last \0 which had been replaced with ' ' 
  return file;
}

static std::string get_exe(std::size_t pid) {
  char fn[50];
  if (!proc_fname(pid, "exe", fn)) return {};

  char exe[PATH_MAX]; // some very big paths in docker et al
  const ssize_t ln_size = readlink(fn, exe, std::size(exe) - 1);
  if (ln_size < 0) return {};

  std::string_view sv(exe, static_cast<std::size_t>(ln_size));

  // not useful for user to know binary has been replaced
  constexpr std::string_view deleted_suffix = " (deleted)";
  if (sv.ends_with(deleted_suffix)) {
    sv.remove_suffix(deleted_suffix.size());
  }

  // a better `basename()`
  if (const auto slash = sv.rfind('/'); slash != std::string_view::npos) {
    sv.remove_prefix(slash + 1);
  }

  return std::string{sv};
}

[[maybe_unused]] static std::string get_comm(std::size_t pid) {
  return std::string{read_proc_file(pid, "comm")};
}

[[maybe_unused]] static std::uint32_t get_our_pid() {
  auto bufsv = read_proc_file(0, "stat");
  return qparse(bufsv);
}

std::vector<proc> get_procs(const std::optional<posix_regex>& maybe_pattern, pid_t pid_filter,
                            bool display_cmdline) {
  std::vector<proc> procs;
  procs.reserve(512); // reasonable default?
  DIR* dir = opendir("/proc");
  if (!dir) return procs;
  
  struct dirent* entry;                       // NOLINT uninitialized
  while ((entry = readdir(dir)) != nullptr) { // NOLINT not thread-safe
    if (entry->d_type == DT_DIR) {
      if (const char fc = entry->d_name[0]; fc < '0' || fc > '9')
        continue; // all pid directories in /proc should start with a digit

      const auto pid = static_cast<pid_t>(qparse(entry->d_name));

      // if it doesn't match the user provided pid, then skip and don't do the hard work
      if (pid_filter != -1 && pid != pid_filter) continue;

      std::string exe = get_exe(pid); // prefer exe to comm as better grouping for mtop
      if (exe.empty()) continue;      // kernel thread or deleted process

      proc proc_tmp{std::move(exe), pid};
      if (display_cmdline) {
        proc_tmp.cmdline = get_cmdline(pid);
      }
      // if it doesn't match the user provided regex, then skip and don't do the hard work
      if (maybe_pattern && !maybe_pattern->match(display_cmdline ? proc_tmp.cmdline : proc_tmp.exe))
        continue;

      procs.push_back(std::move(proc_tmp));
      if (!parse_smaps(procs.back())) procs.pop_back(); // process likely died in the meantime
    }
  }
  closedir(dir);
  return procs; // return the updated version
}
