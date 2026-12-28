#pragma once

#include "cli/options.h"
#include <cstdio>

namespace Flua::Cli {

struct Command {
  BuildOptions build;
  bool help = false, version = false, list = false;
  bool run = false;
  String target, image, platform;
  Vec<String> arguments, wasi;

  void parse(int argc, char **argv);
  void validate();
  int execute();
};

bool same_file(const String &a, const String &b);
int error(const String &operation);
bool redirect_output(const String &path);
int wait_for(int pid);
int disassemble(const BuildOptions &options, const String &target, const String &output);
int run_program(const Command &cmd);

[[noreturn]] void fail(const String &message);
void usage(FILE *stream);
int main(int argc, char **argv);

}
