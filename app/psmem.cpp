#include "ankerl/unordered_dense.h"
#include "fmt/base.h"
#include "fmt/chrono.h" // IWYU pragma: keep
#include "fmt/core.h"
#include "termbox2.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <csignal> // IWYU pragma: keep
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <exception>
#include <fcntl.h>
#include <ratio>
#include <span>
#include <string>
#include <string_view>
#include <sys/types.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

#define ARRLEN(arr) (sizeof(arr) / sizeof((arr)[0]))

inline bool is_digit(char c) { return c >= '0' && c <= '9'; }

inline bool is_hexdigit(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'); }

inline bool is_uppercase(char c) { return c >= 'A' && c <= 'Z'; }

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
inline std::uint32_t qparse(std::string_view sv) {
  int val = 0;
  for (const char* p = sv.begin(); p != sv.end() && *p >= '0' && *p <= '9'; ++p)
    val = val * 10 + (*p - '0');
  return val;
}

// `str` must have a null terminator
// parsing will stop, without error, as soon as non-digits are encountered
// if no digits are found, zero is returned
// negatives are not supported
inline std::uint32_t qparse(const char* str) {
  int val = 0;
  for (const char* p = str; *p >= '0' && *p <= '9'; ++p) val = val * 10 + (*p - '0');
  return val;
}

struct proc {
  std::string exe;
  int         pid;

  std::uint32_t rss_kb     = 0; // not used for accounting, just to detect change
  std::uint32_t private_kb = 0;

  std::uint32_t shared_kb      = 0;
  std::uint32_t shared_huge_kb = 0;

  std::uint32_t swap_kb = 0;

  std::uint32_t proc_count = 1;

  proc(std::string exe_, int pid_) : exe{std::move(exe_)}, pid{pid_} {};

  [[nodiscard]] std::uint32_t total_ram_kb() const { return private_kb + shared_kb; }

  proc& operator+=(const proc& other) {
    rss_kb += other.rss_kb; // slightly redundant and very misleading
    private_kb += other.private_kb;
    shared_kb += other.shared_kb;
    shared_huge_kb += other.shared_huge_kb;
    swap_kb += other.swap_kb;
    ;
    if (other.proc_count != 1)
      fmt::println(stderr, "Warning: Should not be combining groups: {} ({})", other.exe,
                   other.pid);
    proc_count++;
    return *this;
  }
};

//
// globals
//
static std::size_t page_size_kb;
static char        filebuf[4096];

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

// compile time hashing
constexpr std::uint32_t fnv1a(std::string_view s) {
  std::uint32_t hash = 2166136261U;
  for (const char c: s) {
    hash ^= static_cast<uint8_t>(c);
    hash *= 16777619U;
  }
  return hash;
}

void parse_smaps(proc& pr) {
  auto file = read_proc_file(pr.pid, "smaps_rollup");

  std::uint32_t private_huge_kb = 0; // temp var
  std::uint32_t pss_kb          = 0; // temp var

  while (!file.empty()) {
    if (!is_uppercase(file[0])) {
      file = nextline(file); // invalid line (eg the first)
      continue;
    }
    auto colon = file.find(':');
    auto key   = file.substr(0, colon);
    auto val   = ltrim(file.substr(colon + 1)); // only parse in selected switch/cases below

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
      pr.private_kb += qparse(val); // NB should be 2 lines so +=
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
      pr.shared_huge_kb = qparse(val);
      break;
    case fnv1a("Private_Hugetlb"):
      private_huge_kb = qparse(val);
      break;
    case fnv1a("Swap"):
      // pr.swap_kb = qparse(val);
      // don't collect this anymore because we always `have_swap_pss` and just use that
      break;
    case fnv1a("SwapPss"):
      pr.swap_kb = qparse(val);
      break;
    case fnv1a("Locked"):
      break; // ignore, not interested
    default:
      fmt::println(stderr, "Warning: Unknown illegal smaps entry: '{}' for process {} ({})", key,
                   pr.exe, pr.pid);
    }
    file = nextline(file);
  }
  pr.shared_kb = pss_kb - pr.private_kb;
  pr.private_kb += private_huge_kb; // add after because pss does not a/c for huge pages
}

// very fast way to check rss
// used as descriminator to decide whether to recheck the expensive smaps_rollup
void parse_rss(proc& pr) {
  auto file = read_proc_file(pr.pid, "statm");
  if (file.empty()) return;
  file.remove_prefix(file.find_first_of(' ') + 1);
  pr.rss_kb = qparse(file) * page_size_kb;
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

std::uint32_t get_our_pid() {
  auto bufsv = read_proc_file(0, "stat");
  return qparse(bufsv);
}

// old procs should be sorded by pid
// they should be if they were assigned from previous call of this function
std::vector<proc> get_procs(const std::vector<proc>& old_procs, bool first_run = false) {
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
      parse_rss(proc); // always grab the cheap, but inaccurate rss
      if (first_run) parse_smaps(proc);
    }
  }
  closedir(dir);
  std::ranges::sort(procs, [](const proc& a, const proc& b) { return a.pid < b.pid; });
  if (first_run) return procs; // already done hard smaps work above, don't be clever

  // try to avoid calling smaps as often as possible
  // only do so for processes whose rss has changed
  auto old_it = old_procs.begin();
  auto new_it = procs.begin();

  while (old_it != old_procs.end() && new_it != procs.end()) {
    if (old_it->pid < new_it->pid) {
      ++old_it; // only in old: process died, just skip and discard it
    } else if (new_it->pid < old_it->pid) {
      parse_smaps(*new_it); // only in new: process spawned, keep it, enrich it, and move on
      ++new_it;
    } else {
      if (old_it->rss_kb == new_it->rss_kb) {
        // if rss hasn't changed, its other values are also likely the same, so copy
        new_it->private_kb     = old_it->private_kb;
        new_it->shared_kb      = old_it->shared_kb;
        new_it->shared_huge_kb = old_it->shared_huge_kb;
        new_it->swap_kb        = old_it->swap_kb;
      } else {
        // rss has changed, need ask kernel to do the expensive work again
        parse_smaps(*new_it);
      }
      ++old_it;
      ++new_it;
    }
  }
  return procs; // return the updated version
}

struct cursor {
  unsigned short x;
  unsigned short y;
};

static cursor cur;

template <typename... T>
void print_fmt(uintattr_t fg, uintattr_t bg, fmt::format_string<T...> fmtstr, T&&... args) {
  char opbuf[512];
  auto [it, size] = fmt::format_to_n(opbuf, ARRLEN(opbuf) - 1, fmtstr, std::forward<T>(args)...);
  // stamp out formatted string and keep track of cursor
  for (unsigned short i = 0; i != size; ++i) tb_set_cell(cur.x++, cur.y, opbuf[i], fg, bg);
}

template <typename... T>
void print_fmt(fmt::format_string<T...> fmtstr, T&&... args) {
  print_fmt(TB_DEFAULT, TB_DEFAULT, fmtstr, std::forward<T>(args)...);
}

template <typename... T>
void println_fmt(uintattr_t fg, uintattr_t bg, fmt::format_string<T...> fmtstr, T&&... args) {
  print_fmt(fg, bg, fmtstr, std::forward<T>(args)...);
  // wipe rest of line
  for (int i = cur.x; i != tb_width(); ++i) tb_set_cell(cur.x++, cur.y, ' ', fg, bg);
  cur.x = 0;
  ++cur.y;
}

template <typename... T>
void println_fmt(fmt::format_string<T...> fmtstr, T&&... args) {
  println_fmt(TB_DEFAULT, TB_DEFAULT, fmtstr, std::forward<T>(args)...);
}

int main() {
  try {
    assert(sysconf(_SC_PAGESIZE) % 1024 == 0); // always true for linux
    page_size_kb = static_cast<std::size_t>(sysconf(_SC_PAGE_SIZE)) / 1024;
    // fmt::println("terminal size={}x{}", window_size.ws_col, window_size.ws_row);

    // struct tb_event ev;
    int y = 0;
    tb_init();
    tb_printf(0, y++, TB_GREEN, 0, "hello from termbox");

    // TODO
    // noecho();
    // keypad(stdscr, TRUE);
    // nodelay(stdscr, TRUE);
    tb_hide_cursor();
    tb_clear();

    std::vector<proc> procs;
    procs.reserve(512); // reasonable default?

    std::chrono::duration<double, std::milli> time_render{};

    bool first_run = true;

    while (true) {
      using clk  = std::chrono::high_resolution_clock;
      auto start = clk::now();

      cur = {0, 0};

      if (geteuid() != 0) {
        println_fmt(TB_YELLOW | TB_BOLD, TB_DEFAULT,
                    "Warning: You are not root, limited processes will be shown.");
      }

      procs     = get_procs(procs, first_run); // update our list of procs
      first_run = false;

      auto map = ankerl::unordered_dense::map<std::string, proc>{};
      map.reserve(procs.size() * 2 / 3); // guess at how many groups, ot avoid some re-allocs
      for (const auto& proc: procs) {
        auto [it, inserted] = map.try_emplace(proc.exe, proc);
        if (!inserted) it->second += proc;
      }

      std::vector<proc> gr_procs;
      gr_procs.reserve(map.size());
      for (auto& p: map) gr_procs.push_back(std::move(p.second));
      std::ranges::sort(gr_procs, [](const proc& a, const proc& b) {
        return a.total_ram_kb() > b.total_ram_kb();
      });

      auto time_compute = std::chrono::duration<double, std::milli>{clk::now() - start};
      start             = clk::now(); // timing render

      println_fmt("mtop - Tasks: {}, Groups: {}, Elapsed: {:.1f} ms, Render: {:.1f} ms",
                  procs.size(), gr_procs.size(), time_compute.count(), time_render.count());

      print_fmt("Total Memory used: ");
      println_fmt(TB_DEFAULT | TB_BOLD, TB_DEFAULT, "{:.1f} MiB",
                  std::ranges::fold_left(procs, 0, [](std::uint32_t agg, const proc& p) {
                    return agg + p.total_ram_kb();
                  }) / 1024.0);

      println_fmt("");

      println_fmt(TB_DEFAULT | TB_REVERSE, TB_DEFAULT, "{:>10s} {:>10s} {:>10s} {:>10s}   {}",
                  "RSS", "PRIVATE", "SHARED", "TOTAL", "COMMAND");
      for (const auto& proc_gr: gr_procs) {
        println_fmt("{:10.1f} {:10.1f} {:10.1f} {:10.1f}   {} ({})", proc_gr.rss_kb / 1024.0,
                    proc_gr.private_kb / 1024.0, proc_gr.shared_kb / 1024.0,
                    proc_gr.total_ram_kb() / 1024.0, proc_gr.exe, proc_gr.proc_count);

        if (cur.y == tb_height() - 1) break;
      }
      while (cur.y != tb_height() - 1) println_fmt(""); // clear to bottom of screen
      tb_present();

      time_render = std::chrono::duration<double, std::milli>{clk::now() - start};

      using namespace std::chrono_literals;
      std::this_thread::sleep_for(1s);
    }
  } catch (const std::exception& e) {
    fmt::println(stderr, "mtop: An unexpected error occured: {}", e.what());
  }
  tb_shutdown(); // exit ncurses
}
