#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Scan::single_class() const {
  return atoms.size() == 1 && !at_end && !anchored;
}

bool Plan::make_lines(Tag fn, const Vec<Value> &r, int a, int end, Vec<Value> &results) {
  if (protection || running >= 0 || closing_gc || in_close) return false;
  int j = a + 1;
  if (fn == FileLines) {
    if (j == end || r[j++].tag != Stdin) return false;
  } else if (j < end && r[j++].tag != Nil) return false;
  Scan scan;
  scan.lines = true;
  if (j < end) {
    if (j + 1 != end || r[j].tag != Bytes) return false;
    auto *k = known(r[j]);
    StringView format(k->bytes, k->length);
    if (format.starts_with("*")) format.remove_prefix(1);
    if (format != "l" && format != "L") return false;
    scan.keep_break = format == "L";
  }
  results.push_back({Scanner, int(scans.size())});
  scans.push_back(std::move(scan));
  ++line_streams;
  return true;
}

bool Plan::parse_pattern(StringView pattern, Scan &scan) {
  Vec<int> open;
  int required = 0;
  if (pattern.size() > 1024) return false;
  while (!pattern.empty()) {
    if (pattern == "$") {
      scan.at_end = true;
      break;
    }
    int at = int(scan.atoms.size());
    if (pattern.front() == '(') {
      if (scan.groups.size() >= 16) return false;
      bool pos = pattern.starts_with("()");
      if (!pos) open.push_back(int(scan.groups.size()));
      scan.groups.push_back({at, at, pos});
      pattern.remove_prefix(pos ? 2 : 1);
      continue;
    }
    if (pattern.front() == ')') {
      if (open.empty()) return false;
      scan.groups[open.back()].last = at;
      open.pop_back();
      pattern.remove_prefix(1);
      continue;
    }
    if (at >= 32) return false;
    char mask[256];
    int taken = bc_byte_class(pattern.data(), pattern.size(), mask);
    if (!taken) return false;
    pattern.remove_prefix(taken);
    char next = pattern.empty() ? 0 : pattern.front();
    bool repeated = next == '+' || next == '*' || next == '-', optional = next == '?' || next == '*' || next == '-';
    if (optional || repeated) pattern.remove_prefix(1);
    if (!optional) ++required;
    int base = 2;
    for (int c = 0; c < 256; c++) {
      if (!mask[c]) continue;
      int digit = c >= '0' && c <= '9'   ? c - '0'
                  : c >= 'A' && c <= 'Z' ? c - 'A' + 10
                  : c >= 'a' && c <= 'z' ? c - 'a' + 10
                                         : 36;
      base = std::max(base, digit + 1);
    }
    Value data = bytes(StringView(mask, sizeof mask));
    if (data.tag != Bytes) return false;
    scan.atoms.push_back({data, repeated, optional, base, next == '-'});
  }
  if (!required || !open.empty()) return false;
  scan.implicit = scan.groups.empty();
  if (scan.implicit) scan.groups.push_back({0, int(scan.atoms.size()), false});
  int choices = 0;
  for (size_t j = 0; j < scan.atoms.size(); ++j) {
    auto &current = scan.atoms[j];
    if (!current.optional && !current.repeated) continue;
    auto *mask = known(current.mask)->bytes;
    bool overlap = false;
    bool required_suffix = scan.at_end;
    for (size_t n = j + 1; n < scan.atoms.size(); ++n) {
      auto *other = known(scan.atoms[n].mask)->bytes;
      for (int c = 0; c < 256; c++)
        if (mask[c] && other[c]) overlap = true;
      if (!scan.atoms[n].optional) {
        required_suffix = true;
        break;
      }
    }
    current.retry = required_suffix && (overlap || current.minimal);
    if (current.retry && ++choices > 3) return false;
  }
  return true;
}

bool Plan::make_scan(const Vec<Value> &r, int a, int end, Vec<Value> &results) {
  if (end != a + 3 || !r[a + 1].text() || r[a + 2].tag != Bytes) return false;
  const auto *k = known(r[a + 2]);
  Scan scan;
  scan.subject = r[a + 1];
  scan.parent = current_loop;
  if (!parse_pattern(StringView(k->bytes, k->length), scan)) return false;
  if (scan.atoms.size() > 1) ++sequence_scans;
  results.push_back({Scanner, int(scans.size())});
  scans.push_back(std::move(scan));
  return true;
}

Borrow Plan::borrow_info(const Scan &scan, const Scan::Capture &group) {
  int minimum = 0;
  int base = 2;
  bool bounded = group.last - group.first <= 18;
  for (int j = group.first; j < group.last; ++j) {
    const auto &atom = scan.atoms[j];
    if (!atom.optional) ++minimum;
    base = std::max(base, atom.base);
    if (atom.repeated) bounded = false;
  }
  return {-1, {}, minimum, base, bounded};
}

bool Plan::start_scan(const BCProto &p, int pc, Vec<Value> &r, int &active) {
  const auto &prep = p.ops[pc];
  int a = prep.a, end = pc + 2 + prep.bx;
  if (end >= p.count || StringView(p.ops[end - 1].name) != "TFORCALL" || StringView(p.ops[end].name) != "TFORLOOP" ||
      p.ops[end].bx != prep.bx + 2 || p.ops[end - 1].a != a || p.ops[end].a != a)
    return false;
  int count = p.ops[end - 1].c;
  if (count < 1 || a + 3 + count > 256) return false;
  int id = r[a].id;
  if (r[a].tag == Utf8Iterator) {
    if (r[a + 2].tag != Int || !known(r[a + 2]) || known(r[a + 2])->integer != 0 || !r[a + 1].text() ||
        !prove_utf8(r[a + 1]))
      return false;
    Scan unicode;
    unicode.utf8 = true;
    unicode.subject = r[a + 1];
    id = int(scans.size());
    scans.push_back(unicode);
    ++unicode_scans;
  }
  auto &scan = scans[id];
  if (scan.used || scan.parent != active || (active >= 0 && end >= loops[active].end)) return false;
  if (scan.lines && (protection || running >= 0 || closing_gc || in_close)) return false;
  scan.used = true;
  auto s = scan.subject;
  r[a] = integer(0);
  r[a + 1] = scan.lines ? integer(0) : s.tag == Bytes ? integer(i64(known(s)->length)) : emit(TextLength, s, {}, Int);
  r[a + 2] = integer(1);
  open_loop(p, pc, r, active, end, true, true);
  auto &loop = loops[active];
  loop.scan = id;
  loop.subject = s;
  Value start = r[a + 2];
  Vec<Value> items;
  if (scan.lines) {
    loop.lines = true;
    loop.keep_break = scan.keep_break;
    int view = int(borrows.size());
    borrows.push_back({active, {}, 0, 37, false});
    items.push_back(emit(ScanView, {Unknown, view}, start, Span));
  } else if (scan.utf8) {
    Value pos;
    emit(ScanLength, {Unknown, active}, {}, Int);
    if (!calculate(Arithmetic::Add, start, integer(1), pos)) return false;
    items.push_back(pos);
    items.push_back(emit(Codepoint, {Unknown, active}, {}, Int));
  } else {
    Vec<Value> offsets{start};
    Value simple;
    if (scan.single_class()) {
      simple = emit(ScanLength, {Unknown, active}, {}, Int);
      steps.back().nonzero = true;
      Value finish;
      if (!calculate(Arithmetic::Add, start, simple, finish)) return false;
      offsets.push_back(finish);
    } else {
      for (size_t i = 1; i <= scan.atoms.size(); ++i)
        offsets.push_back(emit(MatchBoundary, {Unknown, active}, {Unknown, int(i)}, Int));
    }
    for (auto &group : scan.groups) {
      Value begin = offsets[group.first], length = group.first == 0 && group.last == 1 ? simple : Value{};
      if (group.position) {
        Value pos;
        if (!calculate(Arithmetic::Add, begin, integer(1), pos)) return false;
        items.push_back(pos);
        continue;
      }
      auto description = borrow_info(scan, group);
      description.loop = active;
      description.start = begin;
      description.owner = scan.subject;
      if (length.tag == Unknown && !calculate(Arithmetic::Sub, offsets[group.last], begin, length)) return false;
      steps[length.id].nonzero = description.minimum > 0;
      int view = int(borrows.size());
      borrows.push_back(description);
      items.push_back(emit(ScanView, {Unknown, view}, length, Span));
    }
  }
  for (int j = 0; j < count; ++j)
    r[a + 3 + j] = j < int(items.size()) ? items[j] : literal({BC_NIL});
  return true;
}

}
