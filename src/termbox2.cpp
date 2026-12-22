#include <cstdint>
#include <numeric>
#define TB_IMPL
#include "proc.hpp"
#include "termbox2.hpp"
#include <vector>

cursor cur{};

void render(const std::vector<proc>& procs, const std::vector<proc>& gr_procs, millis time_compute,
            millis time_render) {
  if (cli.group_tasks) {
    println_fmt("mtop - Tasks: {}, Groups: {}, Elapsed: {:.1f} ms, Render: {:.1f} ms", procs.size(),
                gr_procs.size(), time_compute.count(), time_render.count());
  } else {
    println_fmt("mtop - Tasks: {}, Elapsed: {:.1f} ms, Render: {:.1f} ms", procs.size(),
                time_compute.count(), time_render.count());
  }

  print_fmt("Total Memory used: ");
  println_fmt(
      TB_DEFAULT | TB_BOLD, TB_DEFAULT, "{:.1f} MiB",
      std::accumulate(procs.begin(), procs.end(), // NOLINT use C++20 non-ranges algorithm
                      std::uint32_t{0},
                      [](std::uint32_t agg, const proc& p) { return agg + p.total_ram(); }) /
          1024.0);

  println_fmt("");

  if (cli.cmdline) {
    println_fmt(TB_DEFAULT | TB_REVERSE, TB_DEFAULT, "{:>10s} {:>10s} {:>10s}   {}", "PRIVATE",
                "SHARED", "TOTAL", "CMDLINE");
  } else {
    println_fmt(TB_DEFAULT | TB_REVERSE, TB_DEFAULT, "{:>10s} {:>10s} {:>10s}   {}", "PRIVATE",
                "SHARED", "TOTAL", "EXE");
  }
  for (const auto& proc_gr: (cli.group_tasks ? gr_procs : procs)) {
    if (cli.cmdline) {
      println_fmt("{:10.1f} {:10.1f} {:10.1f}   {}", proc_gr.priv / 1024.0, proc_gr.shared / 1024.0,
                  proc_gr.total_ram() / 1024.0, proc_gr.cmdline);
    } else {
      println_fmt("{:10.1f} {:10.1f} {:10.1f}   {} ({})", proc_gr.priv / 1024.0,
                  proc_gr.shared / 1024.0, proc_gr.total_ram() / 1024.0, proc_gr.exe,
                  proc_gr.proc_count, proc_gr.cmdline);
    }

    if (!cli.batch && cur.y == tb_height()) break;
  }
  if (!cli.batch) {
    while (cur.y != tb_height()) println_fmt(""); // clear to bottom of screen
    tb_present();
  }
}
