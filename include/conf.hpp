#pragma once

#include <CLI/CLI.hpp>
#include <string>
#include <sys/types.h>

struct app_config_t {
  bool        batch = false;
  std::string regex_filter;
  bool        ignore_case = false;
  pid_t       pid_filter  = -1; // -1 is no filter
  bool        group_tasks = true;
  bool        cmdline     = false;
  double      delay       = 2.0;
};

extern app_config_t conf;

void define_options(CLI::App& app);

class SpacedFormatter : public CLI::Formatter {
public:
  std::string make_option(const CLI::Option* opt, bool is_positional) const override {
    return CLI::Formatter::make_option(opt, is_positional) + "\n";
  }
};
