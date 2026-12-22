#pragma once

#include "conf.hpp"
#include "fmt/base.h"
#include "proc.hpp"
#include "termbox2.h"
#include <chrono>

#include <ratio>
#include <utility>
#include <vector>

struct cursor {
  unsigned short x;
  unsigned short y;

  constexpr void home() {
    x = 0;
    y = 0;    
  }    
};

extern cursor cur;

template <typename... T>
void print_fmt(uintattr_t fg, uintattr_t bg, fmt::format_string<T...> fmtstr, T&&... args) {
  char opbuf[512]; // format_to(char[],...) is safe as of fmtlib v11.0
  auto fmt_res = fmt::format_to(opbuf, fmtstr, std::forward<T>(args)...);
  // stamp out formatted string and keep track of cursor
  if (conf.batch) {
    *fmt_res.out = '\0'; // this is always safe, and truncates (ie writes the \0) at opbuf+511 at most
    fmt::print("{}", opbuf);
  } else {
    // only print as wide as terminal
    for (auto it = opbuf; it != fmt_res && it - opbuf != tb_width(); ++it)
      tb_set_cell(cur.x++, cur.y, *it, fg, bg);
  }
}

template <typename... T>
void print_fmt(fmt::format_string<T...> fmtstr, T&&... args) {
  print_fmt(TB_DEFAULT, TB_DEFAULT, fmtstr, std::forward<T>(args)...);
}

template <typename... T>
void println_fmt(uintattr_t fg, uintattr_t bg, fmt::format_string<T...> fmtstr, T&&... args) {
  print_fmt(fg, bg, fmtstr, std::forward<T>(args)...);
  // wipe rest of line
  if (conf.batch) {
    fmt::println("");
  } else {    
    for (int i = cur.x; i != tb_width(); ++i) tb_set_cell(cur.x++, cur.y, ' ', fg, bg);
  }    
  cur.x = 0;
  ++cur.y;
}

template <typename... T>
void println_fmt(fmt::format_string<T...> fmtstr, T&&... args) {
  println_fmt(TB_DEFAULT, TB_DEFAULT, fmtstr, std::forward<T>(args)...);
}

using millis = std::chrono::duration<double, std::milli>;

void render(const std::vector<proc>& procs, const std::vector<proc>& gr_procs, millis time_compute,
            millis time_render);
