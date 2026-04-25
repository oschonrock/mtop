#include "ankerl/unordered_dense.h"
#include "fmt/base.h"
#include "fmt/chrono.h" // IWYU pragma: keep
#include "fmt/core.h"
#include "proc.hpp"
#include "termbox2.hpp"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <csignal> // IWYU pragma: keep
#include <cstdint>
#include <dirent.h>
#include <exception>
#include <fcntl.h>
#include <ratio>
#include <sys/types.h>
#include <unistd.h>

int main() {
  try {
    assert(sysconf(_SC_PAGESIZE) % 1024 == 0); // always true for linux
    page_size_kb = static_cast<std::size_t>(sysconf(_SC_PAGE_SIZE)) / 1024;
    // fmt::println("terminal size={}x{}", window_size.ws_col, window_size.ws_row);

    struct tb_event event; // NOLINT Uninitialized
    tb_init();
    tb_hide_cursor();
    tb_clear();

    std::chrono::duration<double, std::milli> time_render{};

    bool stop      = false;
    while (!stop) {
      using clk  = std::chrono::high_resolution_clock;
      auto start = clk::now();

      cur = {0, 0}; // start drawing back at top

      if (geteuid() != 0) {
        println_fmt(TB_YELLOW | TB_BOLD, TB_DEFAULT,
                    "Warning: You are not root, limited processes will be shown.");
      }

      auto procs = get_procs(); // update our list of procs

      auto map = ankerl::unordered_dense::map<std::string, proc>{};
      map.reserve(procs.size() * 2 / 3); // guess at how many groups, ot avoid some re-allocs
      for (const auto& proc: procs) {
        auto [it, inserted] = map.try_emplace(proc.exe, proc);
        if (!inserted) it->second += proc;
      }

      std::vector<proc> gr_procs;
      gr_procs.reserve(map.size());
      for (auto& p: map) gr_procs.push_back(std::move(p.second));
      std::ranges::sort(gr_procs,
                        [](const proc& a, const proc& b) { return a.total_ram() > b.total_ram(); });

      auto time_compute = std::chrono::duration<double, std::milli>{clk::now() - start};
      start             = clk::now(); // timing render

      println_fmt("mtop - Tasks: {}, Groups: {}, Elapsed: {:.1f} ms, Render: {:.1f} ms",
                  procs.size(), gr_procs.size(), time_compute.count(), time_render.count());

      print_fmt("Total Memory used: ");
      println_fmt(TB_DEFAULT | TB_BOLD, TB_DEFAULT, "{:.1f} MiB",
                  std::ranges::fold_left(procs, 0, [](std::uint32_t agg, const proc& p) {
                    return agg + p.total_ram();
                  }) / 1024.0);

      println_fmt("");

      println_fmt(TB_DEFAULT | TB_REVERSE, TB_DEFAULT, "{:>10s} {:>10s} {:>10s}   {}", "PRIVATE",
                  "SHARED", "TOTAL", "COMMAND");
      for (const auto& proc_gr: gr_procs) {
        println_fmt("{:10.1f} {:10.1f} {:10.1f}   {} ({})", proc_gr.priv / 1024.0,
                    proc_gr.shared / 1024.0, proc_gr.total_ram() / 1024.0, proc_gr.exe,
                    proc_gr.proc_count);

        if (cur.y == tb_height()) break;
      }
      while (cur.y != tb_height()) println_fmt(""); // clear to bottom of screen
      tb_present();

      time_render = std::chrono::duration<double, std::milli>{clk::now() - start};

      using namespace std::chrono_literals;
      using std::chrono::duration_cast;
      using int_millis = std::chrono::duration<int, std::milli>;

      auto delay_start = clk::now();
      for (auto delay_time = clk::now() - delay_start; delay_time < 1s && !stop;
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
    fmt::println(stderr, "mtop: An unexpected error occured: {}", e.what());
  }
  tb_shutdown(); // exit ncurses
}
