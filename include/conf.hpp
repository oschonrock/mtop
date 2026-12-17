#pragma once

#include <CLI/CLI.hpp>

struct cli_config_t {
  bool batch;
  std::string regex_filter;
  bool ignore_case;
};

extern cli_config_t cli;

void define_options(CLI::App& app);

