#include "cli/profile.h"
#include "support/common.h"
#include <sys/stat.h>

namespace Flua {
namespace {

StringView profile_string(yyjson_val *object, const char *key) {
  auto value = yyjson_obj_get(object, key);
  if (!yyjson_is_str(value)) return {};
  return {yyjson_get_str(value), yyjson_get_len(value)};
}

String number(u64 n) {
  String digits = std::to_string(n);
  String result;
  for (size_t i = 0; i < digits.size(); ++i) {
    if (i && (digits.size() - i) % 3 == 0) result += ',';
    result += digits[i];
  }
  return result;
}

String label(const Bundle &bundle, int id) {
  auto &unit = bundle.unit_for(id);
  auto &p = bundle.image.protos[id];
  String name = p.name_hint ? p.name_hint : (id == unit.base ? "entry" : "<anonymous>");
  String file = unit.path.substr(unit.path.rfind('/') + 1);
  String text = file + ":" + std::to_string(p.line ? p.line : 1) + "  " + name;
  for (char &c : text)
    if ((unsigned char)c < 32 || c == 127) c = '?';
  return text;
}

String ratio(u64 fast, u64 total) {
  return total ? number(fast) + " / " + number(total) : "–";
}

}

bool Profile::counter(yyjson_val *object, const char *key, u64 &total) {
  auto value = yyjson_obj_get(object, key);
  if (!yyjson_is_uint(value) || yyjson_get_uint(value) > UINT64_MAX - total) {
    invalid_field = key;
    return false;
  }
  total += yyjson_get_uint(value);
  return true;
}

bool Profile::record(const Bundle &bundle, yyjson_val *event) {
  if (!counter(event, "interpreter_transfers", transfers)) return false;
  ++runs;
  auto mode = profile_string(event, "mode");
  if (mode == "direct") {
    u64 path = 0, high = 0;
    auto buffers = yyjson_obj_get(event, "buffers");
    if (!counter(event, "path", path) || !counter(buffers, "allocated", allocated) ||
        !counter(buffers, "released", released) || !counter(buffers, "live_bytes", live) ||
        !counter(buffers, "peak_bytes", high))
      return false;
    ++direct[path];
    ++direct_runs;
    if (high > peak) peak = high;
    return true;
  }
  auto functions = yyjson_obj_get(event, "functions");
  auto samples = yyjson_obj_get(event, "samples");
  if (mode != "runtime" || !counter(event, "inherited_sequences", inherited) || !counter(event, "dropped", dropped) ||
      !yyjson_is_arr(functions) || !yyjson_is_arr(samples))
    return false;

  size_t i, n;
  yyjson_val *item;
  yyjson_arr_foreach(functions, i, n, item) {
    u64 id = 0;
    if (!counter(item, "id", id) || id >= bundle.protos.size()) return false;
    auto &row = totals[int(id)];
    if (!counter(item, "entries", row.entries) || !counter(item, "fast_entries", row.fast) ||
        !counter(item, "loop_attempts", row.loops) || !counter(item, "fast_loops", row.fast_loops))
      return false;
  }
  yyjson_arr_foreach(samples, i, n, item) {
    u64 id = 0, amount = 0;
    auto site = yyjson_obj_get(item, "pc");
    auto types = profile_string(item, "types");
    if (!counter(item, "id", id) || id >= bundle.protos.size() || !yyjson_is_int(site) ||
        !counter(item, "count", amount) || !amount || types.empty() || types.size() > 10 ||
        types.find_first_not_of("if") != StringView::npos)
      return false;
    i64 pc = yyjson_get_sint(site);
    if (pc < -1 || pc >= bundle.protos[id].count || (yyjson_is_uint(site) && yyjson_get_uint(site) > INT32_MAX))
      return false;
    auto &total = counts[Site{int(id), int(pc), String(types)}];
    if (amount > UINT64_MAX - total) return false;
    total += amount;
  }
  return true;
}

bool Profile::load(const Bundle &bundle, const String &key, const Vec<String> &paths) {
  for (auto &path : paths) {
    auto before = runs;
    struct stat st{};
    String data;
    if (stat(path.c_str(), &st) || !S_ISREG(st.st_mode)) return Bundle::fail("cannot read profile " + path);
    if (st.st_size > 8 * 1024 * 1024) return Bundle::fail(path + " exceeds the 8 MiB profile limit");
    if (!Ftl::read_regular_file(path, data)) return Bundle::fail("cannot read profile " + path);
    size_t begin = 0;
    while (begin < data.size()) {
      size_t end = data.find('\n', begin);
      if (end == String::npos) end = data.size();
      auto doc = yyjson_read(data.data() + begin, end - begin, 0);
      begin = end + 1;
      if (!doc) continue;
      auto event = yyjson_doc_get_root(doc);
      bool relevant = profile_string(event, "event") == "flua-profile";
      bool matches = profile_string(event, "key") == key;
      bool valid = !relevant || !matches || record(bundle, event);
      yyjson_doc_free(doc);
      if (relevant && !matches) return Bundle::fail("profile does not match the input program and its bundled chunks");
      if (invalid_field) return Bundle::fail("invalid " + String(invalid_field) + " in profile " + path);
      if (!valid) return Bundle::fail("invalid profile record in " + path);
    }
    if (runs == before) return Bundle::fail(path + " contains no profile records");
  }
  for (auto &entry : counts)
    ranked.push_back({entry.first, entry.second});
  std::sort(ranked.begin(), ranked.end(),
            [](const Sample &a, const Sample &b) { return a.count != b.count ? a.count > b.count : a.site < b.site; });
  return true;
}

bool Profile::train(AOT::Feedback &feedback) const {
  if (ranked.empty()) return Bundle::fail("no numeric type samples found in profile");
  for (auto &sample : ranked) {
    auto &site = sample.site;
    unsigned mask = 0;
    for (size_t i = 0; i < site.types.size(); ++i)
      if (site.types[i] == 'f') mask |= 1u << i;
    feedback.hints.push_back({site.id, site.pc, unsigned(site.types.size()), mask});
    if (feedback.hints.size() == 512) break;
  }
  return true;
}

void Profile::show(const Bundle &bundle, const AOT::ProgramPlan &paths, bool forced) const {
  std::printf("Runs %s    Direct %s    Interpreter transfers %s\n", number(runs).c_str(), number(direct_runs).c_str(),
              number(transfers).c_str());
  if (direct_runs) {
    const char *prefix = "Direct paths  ";
    for (auto &item : direct) {
      std::printf("%s#%llu (%s)", prefix, (unsigned long long)item.first, number(item.second).c_str());
      prefix = ", ";
    }
    std::printf("\nNative buffers  %s allocated, %s released, %s live bytes, %s peak bytes\n",
                number(allocated).c_str(), number(released).c_str(), number(live).c_str(), number(peak).c_str());
  }
  if (inherited) std::printf("Inherited arrays resolved at entry  %s\n", number(inherited).c_str());
  if (!totals.empty()) {
    std::printf("\nNative function entries and optimized loop completions\n");
    std::printf("%5s  %22s  %22s  Source\n", "ID", "Fast / entries", "Fast / loops");
    Vec<int> ids;
    for (auto &item : totals)
      ids.push_back(item.first);
    auto rank = [&](int id) {
      auto &row = totals.at(id);
      return u128(row.entries) + row.loops;
    };
    std::sort(ids.begin(), ids.end(), [&](int a, int b) { return rank(a) != rank(b) ? rank(a) > rank(b) : a < b; });
    for (size_t i = 0; i < ids.size() && i < 30; ++i) {
      int id = ids[i];
      auto &row = totals.at(id);
      std::printf("%5d  %22s  %22s  %s\n", id, ratio(row.fast, row.entries).c_str(),
                  ratio(row.fast_loops, row.loops).c_str(), label(bundle, id).c_str());
    }
    if (ids.size() > 30) std::printf("Showing 30 of %zu functions by event count.\n", ids.size());
  }
  if (!ranked.empty()) {
    std::printf("\nObserved guard inputs    i = integer, f = float\n");
    for (size_t i = 0; i < ranked.size() && i < 16; ++i) {
      auto &s = ranked[i].site;
      String at = s.pc < 0 ? "entry" : "pc " + std::to_string(s.pc);
      std::printf("%5d  %9s  %-10s  %10s  %s\n", s.id, at.c_str(), s.types.c_str(), number(ranked[i].count).c_str(),
                  label(bundle, s.id).c_str());
    }
    if (dropped) std::printf("Dropped samples  %s\n", number(dropped).c_str());
  }
  auto &plan = paths.report();
  if (runs != direct_runs && !plan.direct && !forced && plan.stopped) {
    std::printf("\nDirect path blocked at %s  pc %d (%s, line %d)\n%s\n", label(bundle, plan.stopped_proto).c_str(),
                plan.stopped_pc, plan.stopped->name, plan.stopped->line, plan.reason());
  }
}

}
