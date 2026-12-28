#pragma once

#include "support/containers.h"

namespace Flua {

struct BuildOptions {
  bool compat = false;
  bool aot_only = false;
  bool profile = false, stats = false, symbols = false;
  bool direct = false;
  bool script_argv = false;
  bool strip = false;
  bool discover = false, loads = false;
  Vec<String> files;
  Vec<String> dirs;
  Vec<String> modules;
  Vec<String> c_modules, c_sources, c_dirs;
  String lua_headers, listing;
  Vec<String> profiles;
  Vec<String> c_defines;
  bool defer_ts = false;

  int level = 3;
  String input, output, mode, input_mode = "text";
};

}
