#pragma once

#include "fmt/base.h"
#include "proc.hpp"
#include "termbox2.h"
#include <chrono>
#include <ratio>
#include <utility>
#include <vector>
#include "conf.hpp"

struct cursor {
  unsigned short x;
  unsigned short y;
};

extern cursor cur;

template <typename... T>
void print_fmt(uintattr_t fg, uintattr_t bg, fmt::format_string<T...> fmtstr, T&&... args) {
  char opbuf[512]; // format_to(char[],...) is safe as of fmtlib v11.0
  auto end = fmt::format_to(opbuf, fmtstr, std::forward<T>(args)...);
  // stamp out formatted string and keep track of cursor
  if (cli.batch) {
    *end = '\0';
    fmt::print("{}", opbuf);
  } else {
    for (auto it = opbuf; it != end; ++it) tb_set_cell(cur.x++, cur.y, *it, fg, bg);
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
  if (cli.batch) {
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
