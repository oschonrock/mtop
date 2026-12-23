#include "conf.hpp"
#include <CLI/CLI.hpp>

app_config_t conf;

void define_options(CLI::App& app) {

  app.add_flag("-b,--batch", conf.batch,
               "Run once, in batch mode, printing to stdout. "
               "The default is to run interactively, and repeatedly, in a TUI.");

  app.add_option("-r,--regex", conf.regex_filter,
                 "Filter executable name by `grep -E` style regular expression. The default is "
                 "show all processes.");

  app.add_flag(
      "-i,--ignore-case", conf.ignore_case,
      "Ignore case when matching by regular expression. The default is match case sensitively.");

  app.add_option(
         "-p,--pid", conf.pid_filter,
         "Filter by process id. The default is to show all processes. Implies -G,--no-group.")
      ->check(CLI::PositiveNumber); // pid=0 is not sensible on linux

  app.add_flag(
      "-g,--group,!-G,!--no-group", conf.group_tasks,
      "Enable or disable grouping of tasks. The default is to group tasks by executable name.");

  app.add_flag("-c,--cmdline", conf.cmdline,
               "Show full command line for each task. Implies -G,--no-group. "
               "The default is show just the name of the executable and to group tasks. "
               "When using this option any --regex is matched against the full command line.");

  app.add_option("-d,--delay", conf.delay,
                 "Delay time for interactive display as a fractional number of seconds.")
      ->capture_default_str()
      ->check(CLI::NonNegativeNumber);
}
