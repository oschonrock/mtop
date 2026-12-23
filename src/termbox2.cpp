#include "conf.hpp"
#include "proc.hpp"
#include <cstdint>
#include <numeric>
#include <vector>
#define TB_IMPL
#include "termbox2.hpp"

cursor cur{};

void render(const std::vector<proc>& procs, const std::vector<proc>& gr_procs, millis time_compute,
            millis time_render) {
  if (conf.group_tasks) {
    println_fmt("mtop - Tasks: {}, Groups: {}, Analyze: {:.1f} ms, Render: {:.1f} ms", procs.size(),
                gr_procs.size(), time_compute.count(), time_render.count());
  } else {
    println_fmt("mtop - Tasks: {}, Analyze: {:.1f} ms, Render: {:.1f} ms", procs.size(),
                time_compute.count(), time_render.count());
  }

  print_fmt("Total Memory used: ");
  println_fmt(
      TB_DEFAULT | TB_BOLD, TB_DEFAULT, "{:.1f} MiB",
      std::accumulate(procs.begin(), procs.end(), // NOLINT use C++20 non-ranges algorithm
                      std::uint64_t{0}, // shared memory can get bigger than physical RAM
                      [](std::uint32_t agg, const proc& p) { return agg + p.total_ram(); }) /
          1024.0);

  println_fmt("");

  if (conf.cmdline) {
    println_fmt(TB_DEFAULT | TB_REVERSE, TB_DEFAULT, "{:>10s} {:>10s} {:>10s}   {}", "PRIVATE",
                "SHARED", "TOTAL", "CMDLINE");
  } else {
    println_fmt(TB_DEFAULT | TB_REVERSE, TB_DEFAULT, "{:>10s} {:>10s} {:>10s}   {}", "PRIVATE",
                "SHARED", "TOTAL", "EXE");
  }
  for (const auto& p: (conf.group_tasks ? gr_procs : procs)) {
    if (conf.cmdline) {
      println_fmt("{:10.1f} {:10.1f} {:10.1f}   {}", p.priv / 1024.0, p.shared / 1024.0,
                  p.total_ram() / 1024.0, p.cmdline);
    } else {
      println_fmt("{:10.1f} {:10.1f} {:10.1f}   {} ({})", p.priv / 1024.0, p.shared / 1024.0,
                  p.total_ram() / 1024.0, p.exe, p.proc_count);
    }

    if (!conf.batch && cur.y >= tb_height()) break;
  }
  if (!conf.batch) {
    while (cur.y < tb_height()) println_fmt(""); // clear to bottom of screen
    tb_present();
  }
}
