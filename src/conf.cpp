#include "conf.hpp"

cli_config_t cli;

void define_options(CLI::App& app) {

  app.add_flag("-b,--batch", cli.batch,
               "Run once, in batch mode.");

  app.add_option("-r,--regex", cli.regex_filter,
                 "Filter executable name by `grep -E` style regular expression.");

  app.add_flag("-i,--ignore-case", cli.ignore_case,
               "Ignore case when matching by regular expression.");

}

