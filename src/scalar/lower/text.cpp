#include "scalar/lower.h"

namespace Flua::AOT::Scalar {

Node *Lowering::lower_dictionary(Emitter &out, const Step &s, const Vec<Node *> &values,
                                 const Vec<Node *> &storage) const {
  Value key = s.x;
  Node *p, *n;
  if (key.tag == Bytes) {
    auto *k = plan.known(key);
    p = out.bytes(k->bytes, k->length);
    n = out.b().constant(Ty::I64, k->length);
  } else {
    p = values[key.id];
    if (key.tag == Span) n = values[plan.steps[key.id].y.id];
    else n = out.call(helper(out.m, key.tag == Owned ? "flua_str_length" : "flua_text_len"), {p});
  }
  const char *name = s.action == DictionaryWrite    ? "flua_dict_set"
                     : s.action == DictionaryLookup ? "flua_dict_lookup"
                                                    : "flua_dict_get";
  Node *last;
  if (s.action == DictionaryLookup) {
    last = out.f.new_inst(Op::Alloca, IR::ptr_ty);
    last->imm = 8;
    last->set_align(8);
    out.f.blocks[0]->insert_at(0, last);
  } else last = values[s.y.id];
  return out.call(helper(out.m, name),
                  {storage[plan.buffers.size() + s.dictionary], p, n, out.integer(s.key_case), last});
}

void Lowering::release_text(Emitter &out, const Vec<Node *> &values) const {
  if (plan.text_drops.empty()) return;
  int j = plan.text_drops[values.size()];
  while (j >= 0) {
    out.call(helper(out.m, "flua_str_drop"), {values[j]});
    j = plan.text_next[j];
  }
}

Node *Lowering::lower_text(Emitter &out, const TextOperation &op, const Vec<Node *> &values, const Vec<Node *> &storage,
                           const Vec<Node *> &lengths, Vec<Node *> &counts, Vec<SearchResult> &matches) const {
  auto ir = out.b();
  auto pointer = [&](Value v) {
    if (v.tag != Bytes) return values[v.id];
    auto *k = plan.known(v);
    return out.bytes(k->bytes, k->length);
  };
  auto length = [&](Value v, Node *p) {
    if (v.tag == Bytes) return ir.constant(Ty::I64, plan.known(v)->length);
    if (v.tag == Span || v.tag == OptionalSpan) return values[plan.steps[v.id].y.id];
    if (v.tag == Owned && !plan.text_needed[v.id]) return p;
    if (v.tag == Argument) return out.call(helper(out.m, "flua_optional_len"), {p});
    return out.call(helper(out.m, v.tag == TextPtr ? "flua_text_len" : "flua_str_length"), {p});
  };
  Value x = op.a, y = op.b, z = op.c;
  bool size_only = Plan::text_result(op.kind) && !plan.text_needed[values.size()];
  if (op.kind == FormatInt || op.kind == FormatFloat || op.kind == FormatString)
    return lower_format(out, op, values, size_only ? "_len" : "");
  if (op.kind == RenderInt || op.kind == RenderFloat) {
    const char *name = op.kind == RenderInt ? (size_only ? "flua_str_intlen" : "flua_str_int")
                                            : (size_only ? "flua_str_floatlen" : "flua_str_float");
    return out.call(helper(out.m, name), {values[x.id]});
  }
  Node *a = pointer(x);
  if (op.kind == GetByte) {
    auto *ptr = ir.make(Op::Add, IR::ptr_ty, {a, ir.offset(values[y.id], -1)});
    return ir.make(Op::ZExt, Ty::I64, {ir.load(Ty::I32, Ty::I8, ptr)});
  }
  auto *n = length(x, a);
  if (op.kind == SliceSize) return out.call(helper(out.m, "flua_str_slicelen"), {n, values[y.id], values[z.id]});
  if (op.kind == SliceOffset) {
    auto *zero = ir.constant(Ty::I64, 0);
    auto *start = out.call(helper(out.m, "flua_str_start"), {values[y.id], n});
    return ir.select(ir.cmp(Op::Ne, values[z.id], zero), start, zero);
  }
  if (op.kind == ParseInteger || op.kind == CheckedByte) {
    auto name = op.kind == ParseInteger ? "flua_str_integer" : "flua_str_byte";
    return out.call(helper(out.m, name), {a, n, values[y.id], scratch(out, 1)});
  }
  if (op.kind == Locate) {
    auto *needle = z.text() ? pointer(z) : nullptr;
    return locate(out, op.search, matches[op.search], a, n, values[y.id], needle, needle ? length(z, needle) : nullptr);
  }
  if (op.kind == Replace) return lower_replacement(out, z.id, a, n, values[y.id], size_only, counts);
  if (op.kind == ParseSpan) return out.call(helper(out.m, "flua_str_radix"), {a, n, values[y.id]});
  if (op.kind == Codepoints) return out.call(helper(out.m, "flua_utf8_length"), {a, n});
  if (op.kind == JoinArray) {
    int id = plan.steps[values.size()].buffer;
    String name = plan.buffers[id].tag == Int ? "flua_str_join_ints" : "flua_str_join_floats";
    if (size_only) return out.call(helper(out.m, name + "_len"), {storage[id], lengths[id], n});
    return out.call(helper(out.m, name), {storage[id], lengths[id], a, n});
  }
  if (op.kind == Quote) return out.call(helper(out.m, size_only ? "flua_str_quote_len" : "flua_str_quote"), {a, n});
  if (size_only) {
    if (op.kind == Slice) return out.call(helper(out.m, "flua_str_slicelen"), {n, values[y.id], values[z.id]});
    if (op.kind == Repeat)
      return out.call(helper(out.m, "flua_str_repeatlen"), {n, values[y.id], length(z, pointer(z))});
    if (op.kind == JoinText) return out.call(helper(out.m, "flua_str_joinlen"), {n, length(y, pointer(y))});
    return n;
  }
  if (op.kind == Slice) return out.call(helper(out.m, "flua_str_slice"), {a, n, values[y.id], values[z.id]});
  if (op.kind == Repeat) {
    Node *sep = pointer(z);
    return out.call(helper(out.m, "flua_str_repeat"), {a, n, values[y.id], sep, length(z, sep)});
  }
  if (op.kind == JoinText || op.kind == CompareText) {
    Node *b = pointer(y);
    return out.call(helper(out.m, op.kind == JoinText ? "flua_str_concat" : "flua_str_compare"),
                    {a, n, b, length(y, b)});
  }
  int mode = op.kind == Reverse ? 0 : op.kind == Upper ? 1 : 2;
  return out.call(helper(out.m, "flua_str_transform"), {a, n, out.integer(mode)});
}

Node *Lowering::lower_format(Emitter &out, const TextOperation &op, const Vec<Node *> &values,
                             const char *suffix) const {
  String name = op.kind == FormatInt     ? "flua_str_fmt_int"
                : op.kind == FormatFloat ? "flua_str_fmt_float"
                                         : "flua_str_fmt_text";
  name += suffix;
  Node *arg = values[op.a.id];
  if (op.kind == FormatFloat) arg = Arithmetic::real(out.b(), arg);
  auto *fmt = plan.known(op.b);
  return out.call(helper(out.m, name), {out.bytes(fmt->bytes, fmt->length), arg});
}

void Lowering::write_value(Emitter &out, Value x, const Vec<Node *> &values) const {
  if (x.tag == Owned && plan.streamed[x.id]) {
    lower_format(out, plan.text_ops[plan.steps[x.id].x.id], values, "_write");
    return;
  }
  auto *fn = helper(out.m, String(helper_name({Output, x})));
  if (x.tag == Span || x.tag == OptionalSpan) out.call(fn, {values[x.id], values[plan.steps[x.id].y.id]});
  else if (x.number() || x.optional() || x.tag == TextPtr || x.tag == Owned || x.tag == Predicate)
    out.call(fn, {values[x.id]});
  else {
    const auto &k = plan.steps[x.id].literal;
    String data = x.tag == Bytes ? String(k.bytes, k.length) : x.tag == Nil ? "nil" : k.integer ? "true" : "false";
    out.call(fn, {out.bytes(data.data(), data.size()), out.b().constant(Ty::I64, data.size())});
  }
}

}
