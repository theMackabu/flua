#include "cli/statistics.h"
#include "backend/backend.h"
#include "cli/image.h"
#include "cli/report.h"
#include <sys/stat.h>

namespace Flua {

Statistics::Statistics(bool active) : enabled(active) {
  start = now();
}

Statistics::Clock::time_point Statistics::now() const {
  return enabled ? Clock::now() : Clock::time_point{};
}

double Statistics::ms(Clock::time_point first, Clock::time_point last) {
  return std::chrono::duration<double>(last - first).count() * 1000.0;
}

Statistics::Origin Statistics::origin(const IR::Function &f) {
  if (f.is_runtime || f.c_runtime) return System;
  if (f.name == "main" || f.name == "lua_enter" || f.name == "lua_general" || f.name == "lua_install" ||
      f.name.starts_with("lua_proto_"))
    return Program;
  if (f.name.starts_with("flua_") && f.name != "flua_run_loaded") return Helpers;
  return LinkedC;
}

void Statistics::record(const IR::Function &f) {
  size_t bytes = Ftl::Backend::Executable::code_facts(f).bytes;
  auto group = origin(f);
  sizes[group] += bytes;
  code_bytes += bytes;
  ++functions;
  if (largest.size() == 10 && largest.back().bytes > bytes) return;
  String name;
  Ftl::append_shown_name(name, f.name);
  largest.push_back({std::move(name), bytes, group});
  sort(largest, [](const Body &a, const Body &b) { return a.bytes != b.bytes ? a.bytes > b.bytes : a.name < b.name; });
  if (largest.size() > 10) largest.pop_back();
}

void Statistics::ir(const IR::Module &m) {
  if (enabled)
    for (auto *f : m.funcs)
      for (auto *b : f->blocks)
        ir_ops += b->insts.size();
  lowered = now();
}

void Statistics::code(const IR::Module &m) {
  compiled = now();
  if (enabled)
    for (auto *f : m.funcs)
      if (f->code) record(*f);
}

void Statistics::show(const char *path, const Bundle &bundle, const char *mode, bool loader, bool summary) {
  if (!enabled) return;
  auto end = now();
  size_t words = 0, metadata = 0;
  for (auto &p : bundle.protos)
    words += p.count;
  for (auto &u : bundle.units)
    metadata += u.bc.length;
  struct stat info{};
  long long bytes = ::stat(path, &info) == 0 && S_ISREG(info.st_mode) ? info.st_size : -1;
  constexpr const char *keys[] = {"program", "flua", "linked_c", "ftlc"};
  if (summary) {
    constexpr const char *labels[] = {"Compiled Lua and entry code", "FLua helpers", "Lua runtime and linked C",
                                      "FTLC runtime"};
    std::printf("%s   %s   interpreter %s\n\n", Ftl::target_name().c_str(), mode, loader ? "included" : "omitted");
    std::printf("%11lld bytes   Executable\n%11zu bytes   Serialized Lua chunks\n", bytes, metadata);
    std::printf("%11zu bytes   Function bodies before linking\n\n", code_bytes);
    for (int j = 0; j < Groups; ++j)
      std::printf("%11zu bytes   %s\n", sizes[j], labels[j]);
    FileLayout{}.show(path);
    std::puts("\nLargest function bodies");
    for (auto &body : largest)
      std::printf("%11zu bytes   %-9s %s\n", body.bytes, keys[body.group], body.name.c_str());
    std::puts("\nInlined code is counted in the caller. Headers, padding and data also contribute "
              "to file size.");
    return;
  }
  String top = "[";
  for (const auto &body : largest) {
    if (top.size() > 1) top += ",";
    top += "{\"name\":" + quoted(body.name) + ",\"group\":" + quoted(keys[body.group]) +
           ",\"bytes\":" + std::to_string(body.bytes) + "}";
  }
  top += "]";
  std::fprintf(stderr,
               "{\"event\":\"flua-build\",\"target\":\"%s\",\"mode\":\"%s\","
               "\"interpreter\":%s,\"modules\":%zu,\"scripts\":%zu,\"c_modules\":%zu,\"prototypes\":%"
               "zu,\"instructions\":%zu,"
               "\"embedded_chunk_bytes\":%zu,\"ir_ops\":%zu,\"compiled_functions\":%zu,"
               "\"code_bytes\":%zu,\"file_bytes\":%lld,"
               "\"code_by_origin\":{\"program\":%zu,\"flua\":%zu,\"linked_c\":%zu,\"ftlc\":%zu},"
               "\"largest_functions\":%s,"
               "\"ms\":{\"parse\":%.3f,\"analyze\":%.3f,\"lower\":%.3f,\"optimize_codegen\":%.3f,"
               "\"write\":%.3f,\"total\":%.3f}}\n",
               Ftl::target_name().c_str(), mode, json_bool(loader), bundle.modules.size(), bundle.scripts(),
               bundle.native.size(), bundle.protos.size(), words, metadata, ir_ops, functions, code_bytes, bytes,
               sizes[Program], sizes[Helpers], sizes[LinkedC], sizes[System], top.c_str(), ms(start, parsed),
               ms(parsed, analyzed), ms(analyzed, lowered), ms(lowered, compiled), ms(compiled, end), ms(start, end));
}

}
