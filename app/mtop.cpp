#include "ankerl/unordered_dense.h"
#include "conf.hpp"
#include "fmt/base.h"
#include "fmt/chrono.h" // IWYU pragma: keep
#include "fmt/core.h"
#include "fmt/format.h"
#include "proc.hpp"
#include "termbox2.hpp"
#include <CLI/CLI.hpp>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <csignal> // IWYU pragma: keep
#include <cstdlib>
#include <exception>
#include <memory>
#include <optional>
#include <posix_regex.hpp>
#include <ratio>
#include <unistd.h>
#include <utility>
#include <vector>

[[nodiscard]] std::optional<posix_regex> compile_regex_filter(std::string               pattern_str,
                                                              bool                      ignore_case,
                                                              std::vector<std::string>& warnings) {
  if (pattern_str.empty()) {
    return std::nullopt;
  }

  posix_regex pattern(pattern_str, ignore_case);
  if (!pattern.ok()) {
    warnings.push_back(fmt::format("Invalid regex pattern: '{}', ignoring", pattern_str));
    return std::nullopt;
  }

  return pattern; // implicitly moves into std::optional<posix_regex>
}

[[nodiscard]] std::vector<proc> group_and_sort_procs(std::vector<proc>& p, bool group_tasks) {
  if (!group_tasks) {
    std::ranges::sort(p, std::ranges::greater{}, &proc::total_ram);
    return {}; // zero heap allocations
  }

  auto map = ankerl::unordered_dense::map<std::string, proc>{};
  map.reserve(p.size() * 2 / 3); // guess at how many groups, to avoid some re-allocs
  for (const auto& proc: p) {
    auto [it, inserted] = map.try_emplace(proc.exe, proc);
    if (!inserted) it->second += proc;
  }
  std::vector<proc> gr_procs;
  gr_procs.reserve(map.size());
  for (auto& [_, proc]: map) gr_procs.push_back(std::move(proc));
  std::ranges::sort(gr_procs, std::ranges::greater{}, &proc::total_ram);
  return gr_procs;
}

using clk = std::chrono::high_resolution_clock;

bool wait_and_poll_keyboard(clk::time_point frame_start, std::chrono::milliseconds delay_time) {
  using namespace std::chrono_literals;
  using std::chrono::duration_cast;
  using std::chrono::milliseconds;

  const auto deadline = frame_start + delay_time;

  tb_event event{};
  // poll key events at least enough times to drain all buffered key events
  for (int peek_res = TB_OK; peek_res == TB_OK || clk::now() < deadline;) {
    const auto remaining = std::max(0ms, duration_cast<milliseconds>(deadline - clk::now()));
    peek_res             = tb_peek_event(&event, static_cast<int>(remaining.count()));
    if (peek_res == TB_OK && event.type == TB_EVENT_KEY) {
      switch (event.ch) {
      case 'q':
        return false;
        break;
      default:
        break; // ignore
      }
    }
  }
  return true;
}

int main(int argc, char* argv[]) {

  CLI::App app("Display accurate memory usage using `/proc/<pid>/smaps_rollup` in a `top`-like manner.");
  app.formatter(std::make_shared<SpacedFormatter>());
  define_options(app);
  CLI11_PARSE(app, argc, argv);
  if (conf.cmdline) conf.group_tasks = false; // grouping makes no sense for cmdline display
  if (conf.pid_filter != -1) conf.group_tasks = false; // or for a single proc

  const auto delay_time = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::duration<double>(conf.delay));

  try {
    assert(sysconf(_SC_PAGESIZE) % 1024 == 0); // always true for linux
    page_size_kb = static_cast<std::size_t>(sysconf(_SC_PAGE_SIZE)) / 1024;
    // fmt::println("terminal size={}x{}", window_size.ws_col, window_size.ws_row);

    if (!conf.batch) {
      tb_init();
      tb_hide_cursor();
      tb_clear();
    }

    std::vector<std::string> warnings;
    warnings.reserve(5);
    if (geteuid() != 0) {
      warnings.emplace_back("You are not root, limited processes will be shown.");
    }

    const auto maybe_pattern = compile_regex_filter(conf.regex_filter, conf.ignore_case, warnings);

    std::chrono::duration<double, std::milli> render_time{}; // will show zero for first frame
    for (bool running = true; running;) {
      auto frame_start = clk::now();
      cur.home(); // start drawing back at top

      for (const std::string& warning: warnings) {
        if (geteuid() != 0) {
          println_fmt(TB_YELLOW | TB_BOLD, TB_DEFAULT, "{}", warning);
        }
      }

      const auto compute_start = clk::now();
      auto       procs         = get_procs(maybe_pattern, conf.pid_filter, conf.cmdline);
      auto       gr_procs      = group_and_sort_procs(procs, conf.group_tasks);
      auto compute_time = std::chrono::duration<double, std::milli>{clk::now() - compute_start};

      const auto render_start = clk::now();
      render(procs, gr_procs, compute_time, render_time);
      render_time = std::chrono::duration<double, std::milli>{clk::now() - render_start};

      if (conf.batch) break;

      running = wait_and_poll_keyboard(frame_start, delay_time);
    }
  } catch (const std::exception& e) {
    if (!conf.batch) {
      tb_shutdown();
    }
    fmt::println(stderr, "mtop: An unexpected error occured: {}", e.what());
    return EXIT_FAILURE;
  }
  if (!conf.batch) {
    tb_shutdown();
  }
}
