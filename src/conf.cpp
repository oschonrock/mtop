#include "conf.hpp"

cli_config_t cli;

void define_options(CLI::App& app) {

  // app.add_option("-b,--batch", cli.input_filename,
  //                "Run in batch mode")
  //     ->required();

  app.add_flag("-b,--batch", cli.batch,
               "Run once, in batch mode.");

}

