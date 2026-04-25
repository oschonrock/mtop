#pragma once

#include "termbox2.h"
#include "fmt/base.h"
#include <utility>

struct cursor {
  unsigned short x;
  unsigned short y;
};

extern cursor cur;

template <typename... T>
void print_fmt(uintattr_t fg, uintattr_t bg, fmt::format_string<T...> fmtstr, T&&... args) {
  char opbuf[512]; // format_to(char[],...) is safe as of fmtlib v12.0
  auto end = fmt::format_to(opbuf, fmtstr, std::forward<T>(args)...);
  // stamp out formatted string and keep track of cursor
  for (unsigned short i = 0; i != end - opbuf; ++i) tb_set_cell(cur.x++, cur.y, opbuf[i], fg, bg);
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

