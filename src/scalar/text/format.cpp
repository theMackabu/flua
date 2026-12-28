#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

bool Plan::format_item(int id, StringView spec, Value value, Value &result) {
  char suffix = spec.back();
  if (StringView("cdiouxXeEfgGqs").find(suffix) == StringView::npos) return false;
  if (spec == "%s") return pure_call(ToString, value, result);
  if (spec == "%q" && value.text() && !known(value)) {
    result = text_op(Quote, value, {}, {});
    return true;
  }
  Value item = bytes(spec);
  if (item.tag == Unknown) return false;
  Vec<Value> folded;
  if (!fold_builtin(id, {item, known(value) ? value : integer(1)}, 0, 2, folded) || folded.size() != 1) return false;
  if (known(value)) {
    result = folded[0];
    return true;
  }
  if (suffix == 's') {
    Value text;
    if (!pure_call(ToString, value, text) || text.tag != TextPtr) return false;
    result = text_op(FormatString, text, item, {});
  } else if (StringView("eEfgG").find(suffix) != StringView::npos) {
    if (!value.number()) return false;
    result = text_op(FormatFloat, value, item, {});
  } else {
    if (suffix == 'q' || value.tag != Int) return false;
    if (suffix != 'c') {
      String native(spec.substr(0, spec.size() - 1));
      native += "ll";
      native += suffix;
      item = bytes(native);
      if (item.tag == Unknown) return false;
    }
    result = text_op(FormatInt, value, item, {});
  }
  return true;
}

bool Plan::format_text(int id, const Vec<Value> &regs, int first, int end, Vec<Value> &results) {
  if (regs[first].tag != Bytes) return false;
  auto *k = known(regs[first]);
  if (k->length > 65536 || end - first > 128) return false;
  StringView format(k->bytes, k->length);
  String literal;
  Vec<Value> parts;
  auto flush = [&]() {
    if (literal.empty()) return true;
    parts.push_back(bytes(literal));
    literal.clear();
    return parts.back().tag == Bytes;
  };
  int arg = first + 1;
  for (size_t i = 0; i < format.size(); i++) {
    if (format[i] != '%') {
      literal += format[i];
      continue;
    }
    size_t start = i++;
    if (i == format.size()) return false;
    if (format[i] == '%') {
      literal += '%';
      continue;
    }
    if (arg == end || !flush()) return false;
    while (i < format.size() && StringView("-+#0 123456789.").find(format[i]) != StringView::npos)
      ++i;
    if (i == format.size() || i - start > 21) return false;
    Value value;
    if (!format_item(id, format.substr(start, i - start + 1), regs[arg++], value)) return false;
    parts.push_back(value);
  }
  if (!flush()) return false;
  results.push_back(join_parts(parts));
  return results.back().tag != Unknown;
}

}
