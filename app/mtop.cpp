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

int main(int argc, char* argv[]) {

  CLI::App app("Display accurate memory usage in a `top`-like manner.");
  app.formatter(
      std::make_shared<SpacedFormatter>()); // Apply custom formatter with extra \n for --help
  define_options(app);
  CLI11_PARSE(app, argc, argv);
  if (conf.cmdline) conf.group_tasks = false; // grouping makes no sense for cmdline display
  if (conf.pid_filter != -1) conf.group_tasks = false; // grouping makes no sense for a single proc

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

    std::optional<posix_regex> maybe_pattern;
    if (!conf.regex_filter.empty()) {
      posix_regex pattern(conf.regex_filter, conf.ignore_case);
      if (pattern.ok()) {
        maybe_pattern.emplace(std::move(pattern));
      } else {
        warnings.push_back(fmt::format("Invalid regex pattern: '{}', ignoring", conf.regex_filter));
      }
    }

    std::chrono::duration<double, std::milli> time_render{};
    tb_event                                  event{};
    bool                                      stop = false;
    while (!stop) {
      using clk  = std::chrono::high_resolution_clock;
      auto start = clk::now();

      cur.home(); // start drawing back at top

      for (const std::string& warning: warnings) {
        if (geteuid() != 0) {
          println_fmt(TB_YELLOW | TB_BOLD, TB_DEFAULT, "{}", warning);
        }
      }

      auto procs = get_procs(maybe_pattern, conf.pid_filter, conf.cmdline); // update list of procs

      std::vector<proc> gr_procs;
      if (conf.group_tasks) {
        auto map = ankerl::unordered_dense::map<std::string, proc>{};
        map.reserve(procs.size() * 2 / 3); // guess at how many groups, to avoid some re-allocs
        for (const auto& proc: procs) {
          auto [it, inserted] = map.try_emplace(proc.exe, proc);
          if (!inserted) it->second += proc;
        }

        gr_procs.reserve(map.size());
        for (auto& p: map) gr_procs.push_back(std::move(p.second));
        std::ranges::sort(
            gr_procs, [](const proc& a, const proc& b) { return a.total_ram() > b.total_ram(); });
      } else {
        std::ranges::sort(
            procs, [](const proc& a, const proc& b) { return a.total_ram() > b.total_ram(); });
      }
      auto time_compute = std::chrono::duration<double, std::milli>{clk::now() - start};
      start             = clk::now(); // timing render

      render(procs, gr_procs, time_compute, time_render);

      time_render = std::chrono::duration<double, std::milli>{clk::now() - start};
      if (conf.batch) break;

      using namespace std::chrono_literals;
      using std::chrono::duration_cast;
      using int_millis  = std::chrono::duration<int, std::milli>;
      auto delay_millis = int_millis{static_cast<int>(conf.delay * 1000)};

      auto delay_start = clk::now();
      for (auto delay_time = clk::now() - delay_start; delay_time < delay_millis && !stop;
           delay_time      = clk::now() - delay_start) {
        // sleep and react to events for remaining time
        auto peek_res = tb_peek_event(&event, duration_cast<int_millis>(delay_time).count());
        if (peek_res == 0) {
          if (event.type == TB_EVENT_KEY) {
            switch (event.ch) {
            case 'q':
              stop = true;
              break;
            default:
              break; // ignore
            }
          }
        }
      }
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
