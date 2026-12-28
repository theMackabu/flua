#include "scalar/lower.h"

namespace Flua::AOT::Scalar {

void Lowering::guard_inputs(Emitter &out, BB *fallback) const {
  for (size_t j = 0; j < plan.assumptions.size(); j++) {
    const auto &fact = plan.assumptions[j];
    if (fact.valid_utf8) {
      auto *valid = out.call(helper(out.m, "flua_utf8_valid"), {out.args[j + 2]});
      auto *proceed = out.f.new_block();
      out.b().branch(out.b().cmp(Op::Ne, valid, out.integer(0)), proceed, fallback);
      out.here = proceed;
    }
    if (fact.bounded_digits) {
      auto *valid = out.call(helper(out.m, "flua_str_short_digits"), {out.args[j + 2]});
      auto *proceed = out.f.new_block();
      out.b().branch(out.b().cmp(Op::Ne, valid, out.integer(0)), proceed, fallback);
      out.here = proceed;
    }
    if (fact.minimum != (-0x7fffffffffffffffLL - 1)) {
      auto *within = out.f.new_block();
      auto *ok = out.b().cmp(Op::Sge, out.args[j + 2], out.b().constant(Ty::I64, fact.minimum));
      out.b().branch(ok, within, fallback);
      out.here = within;
    }
    if (fact.maximum == 0x7fffffffffffffffLL) continue;
    auto *within = out.f.new_block();
    auto *ok = out.b().cmp(Op::Sle, out.args[j + 2], out.b().constant(Ty::I64, fact.maximum));
    out.b().branch(ok, within, fallback);
    out.here = within;
  }
}

Node *Lowering::lower_flow(Emitter &out, const FlowCall &call, Vec<IR::Function *> &functions,
                           const Vec<Node *> &values) const {
  auto *&fn = functions[call.body];
  if (!fn) {
    const auto &flow = plan.flows[call.body];
    String name = "lua_proto_" + std::to_string(flow.proto) + "_flow";
    for (auto type : flow.types)
      name += type == Ty::I64 ? "_i64" : "_f64";
    if (flow.graph.known_nonzero) name += "_nz" + std::to_string(flow.graph.known_nonzero);
    fn = IR::find_function(out.m, name.c_str());
    if (!fn) {
      fn = function(out.m, name, {});
      for (auto type : flow.types)
        fn->params.push_back(type);
      fn->ret_ty = flow.graph.result;
      Emitter native(out.m, fn);
      auto graph = flow.graph;
      graph.emit(native);
      native.done();
    }
  }
  Vec<Node *> inputs;
  for (Value arg : call.args)
    inputs.push_back(values[arg.id]);
  return out.call_range(fn, inputs);
}

Node *Lowering::lower_predicate(Emitter &out, const Step &s, const Vec<Node *> &values) const {
  Node *x = values[s.x.id];
  Node *y = s.y.tag == Unknown || s.y.tag == Nil ? out.b().constant(x->ty, 0) : values[s.y.id];
  auto *result = Arithmetic::compare(out, s.test, x, y);
  if (s.jump_true) result = out.b().cmp(Op::Eq, result, out.integer(0));
  return result;
}

StringView Lowering::helper_name(const Step &step) {
  if (step.action == Calculate)
    return Arithmetic::library(step.calc,
                               Arithmetic::result(step.calc, Plan::native_ty(step.x), Plan::native_ty(step.y)));
  if (step.action == ArgAt) return "flua_argument";
  if (step.action == ArgCount) return "flua_nargs";
  if (step.action == BooleanText) return "flua_bool_text";
  if (step.action == TextLength) return step.x.tag == Owned ? "flua_str_length" : "flua_text_len";
  if (step.action == ArgType) return "flua_argtype";
  if (step.action == PrintRest) return "flua_write_rest";
  if (step.action == SortArray) return "flua_array_sort";
  if (step.action == MoveArray) return "flua_array_move";
  if (step.action == FlushOutput) return "flua_write_flush";
  if (step.action == Line) return "flua_write_line";
  if (step.action == Tab) return "flua_write_tab";
  if (step.action != Output) return {};
  if (step.x.tag == OptionalSpan) return "flua_str_write_view";
  if (step.x.tag == OptionalInt) return "flua_dict_print";
  if (step.x.tag == Predicate) return "flua_write_bool";
  if (step.x.tag == Owned) return "flua_str_write";
  if (step.x.tag == Argument || step.x.tag == TextPtr) return "flua_write_argument";
  if (step.x.tag == Int) return "flua_write_int";
  if (step.x.tag == Float) return "flua_write_float";
  return "flua_write_bytes";
}

bool Lowering::needs(StringView name) const {
  if (!name.starts_with("flua_")) return false;
  if (!plan.direct) return true;
  if (plan.line_streams && name.starts_with("flua_lines_")) return true;
  if (!plan.growing.empty() && name.starts_with("flua_vector_")) return true;
  if ((!plan.dictionaries.empty() || !plan.searches.empty() || plan.integer_parses || plan.byte_checks) &&
      (name.starts_with("flua_dict_") || name == "flua_str_length" || name == "flua_text_len"))
    return true;
  if ((!plan.scans.empty() || !plan.substitutions.empty() || !plan.searches.empty()) && name == "flua_scan")
    return true;
  if ((!plan.scans.empty() || !plan.text_ops.empty()) && name.starts_with("flua_utf8_")) return true;
  if (plan.streamed_count && name.starts_with("flua_write_")) return true;
  if (!plan.text_ops.empty() &&
      (name.starts_with("flua_str_") || name == "flua_text_len" || name == "flua_optional_len"))
    return true;
  if (!plan.backedges_ir.empty() && (name == "flua_forlimit" || name == "flua_compare_if" || name == "flua_int_mod" ||
                                     name == "flua_int_div" || name.starts_with("flua_float_")))
    return true;
  if (name == "flua_forlimit") {
    if (!plan.flows.empty()) return true;
    for (auto &loop : plan.loops)
      if (loop.last.tag == Float) return true;
  }
  if (name == "flua_compare_if") {
    for (auto &flow : plan.flows)
      if (flow.graph.compares_mixed) return true;
    for (auto &s : plan.steps)
      if (s.action == CompareValue && s.x.number() && s.x.tag != s.y.tag) return true;
  }
  if (name == "flua_int_div" || name == "flua_int_mod" || name.starts_with("flua_float_"))
    if (!plan.flows.empty()) return true;
  if ((plan.heap_bytes || plan.dynamic_buffers) && (name == "flua_array_new" || name == "flua_array_drop")) return true;
  for (auto &step : plan.steps)
    if (helper_name(step) == name) return true;
  return false;
}

Vec<Node *> Lowering::lower_steps(Emitter &out) const {
  auto &m = out.m;
  Vec<IR::Function *> flow_bodies(plan.flows.size(), nullptr);
  Vec<LoopIR> loop_ir(plan.loops.size());
  Vec<Node *> builders(plan.growing.size(), nullptr);
  Vec<Node *> storage(plan.buffers.size(), nullptr), lengths(plan.buffers.size(), nullptr);
  Vec<Node *> counts(plan.substitutions.size(), nullptr);
  Vec<SearchResult> matches(plan.searches.size());
  for (size_t j = 0; j < plan.dictionaries.size(); ++j)
    storage.push_back(out.call(helper(out.m, "flua_dict_new"), {}));
  DropSchedule drops(plan.steps, plan.buffers, plan.dictionaries.size());
  Vec<DiamondIR> branches;
  Vec<Node *> region_values;
  Vec<Node *> values;
  UnorderedMap<int, IR::Function *> bodies;
  for (auto &s : plan.steps) {
    drops.release(out, storage, values.size());
    release_text(out, values);
    auto ir = out.b();
    Node *v = nullptr;
    auto x = s.x, y = s.y;
    if (s.action == CompareValue) v = lower_predicate(out, s, values);
    else if (s.action == SearchPosition) v = position(out, matches[x.id], x.id, y.id);
    else if (s.action == ReplacementCount) v = counts[x.id];
    else if (s.action == OperateText) {
      if (plan.streamed.empty() || !plan.streamed[values.size()])
        v = lower_text(out, plan.text_ops[x.id], values, storage, lengths, counts, matches);
    } else if (s.action == Output) {
      if (s.output < 0) write_value(out, x, values);
      else
        for (auto part : plan.output_parts[s.output])
          write_value(out, part, values);
    } else if (s.action == Parameter) v = out.args[x.id];
    else if (s.action == TextLength && x.tag == Owned && !plan.text_needed[x.id]) v = values[x.id];
    else if (s.action == TextLength && x.tag == Span) v = values[plan.steps[x.id].y.id];
    else if (s.action == ScanLength) v = loop_ir[x.id].measure(out, values[plan.loops[x.id].index]);
    else if (s.action == MatchBoundary) v = loop_ir[x.id].boundary(out, y.id);
    else if (s.action == CloseLines) {
      out.call(helper(out.m, "flua_lines_close"), {loop_ir[x.id].reader});
    } else if (s.action == CaptureSize || s.action == ScanView) {
      const auto &view = plan.borrows[x.id];
      if (view.fallback.tag == Bytes) v = lower_default_capture(out, view, values, s.action == CaptureSize);
      else if (view.query >= 0) v = borrowed_capture(out, matches[view.query], view, s.action == CaptureSize);
      else if (view.loop < 0) {
        auto *k = plan.known(view.owner);
        auto *text = k ? out.bytes(k->bytes, k->length) : values[view.owner.id];
        v = ir.make(Op::Add, IR::ptr_ty, {text, values[view.start.id]});
      } else {
        auto &loop = loop_ir[view.loop];
        if (loop.reader) v = out.call(helper(out.m, "flua_lines_data"), {loop.reader});
        else v = ir.make(Op::Add, IR::ptr_ty, {loop.subject, values[view.start.id]});
      }
    } else if (s.action == Codepoint) v = loop_ir[x.id].codepoint;
    else if (s.action == Branch) {
      branches.emplace_back();
      branches.back().begin(out, s, values);
    } else if (s.action == Alternate || s.action == Join) {
      auto &branch = branches.back();
      ir.branch(nullptr, branch.join);
      out.here = s.action == Alternate ? branch.other : branch.join;
      if (s.action == Join) branches.pop_back();
    } else if (s.action == Merge) {
      v = ir.make(Op::Phi, values[x.id]->ty, {values[x.id], values[y.id]});
    } else if (s.action == DefaultText) {
      auto &k = plan.steps[y.id].literal;
      auto *bytes = ir.make(Op::StrAddr, IR::ptr_ty);
      bytes->imm = m.strings.size();
      m.strings.push_back(String(k.bytes, k.length));
      m.string_used.push_back(true);
      auto *test = ir.cmp(Op::Ne, values[x.id], ir.constant(Ty::I64, 0));
      v = ir.select(test, values[x.id], bytes);
    } else if (s.action == BeginRegion) {
      const auto &region = plan.backedges_ir[x.id];
      auto graph = region.graph;
      Vec<Node *> args;
      for (auto value : region.inputs)
        args.push_back(values[value.id]);
      graph.emit(out, &args);
      region_values.resize(graph.proto->stack, nullptr);
      for (int reg : graph.outputs)
        region_values[reg] = graph.input[graph.exit][reg].node;
    } else if (s.action == RegionValue) v = region_values[x.id];
    else if (s.action == BeginLoop) {
      for (int id : plan.loops[x.id].builders)
        builders[id] = out.call(helper(m, "flua_vector_new"), {});
      for (int id : plan.loops[x.id].initialize) {
        lengths[id] = plan.buffers[id].extent(out, values);
        storage[id] = plan.buffers[id].allocate(out, values, lengths[id]);
      }
      auto &loop = plan.loops[x.id];
      if (loop.dictionary >= 0) loop_ir[x.id].dictionary = storage[plan.buffers.size() + loop.dictionary];
      if (loop.scan >= 0) init_scan(out, loop_ir[x.id], plan.scans[loop.scan], values);
      v = loop_ir[x.id].begin(out, loop, values, plan.forward(loop.stride) ? 1 : -1);
    } else if (s.action == Carry) v = ir.make(Op::Phi, values[x.id]->ty, {values[x.id]});
    else if (s.action == EndLoop) {
      auto &l = plan.loops[x.id];
      loop_ir[x.id].finish(out, l, values, plan.forward(l.stride) ? 1 : -1);
    } else if (s.action == DictionaryLength || s.action == DictionaryItem) {
      auto *fn = helper(m, s.action == DictionaryLength ? "flua_dict_key_length" : "flua_dict_item");
      v = out.call(fn, {storage[plan.buffers.size() + s.dictionary], values[x.id]});
    } else if (s.action == DictionaryDefault) {
      v = out.call(helper(m, "flua_dict_default"), {values[x.id], values[y.id]});
    } else if (s.action == DictionaryEqual) {
      v = out.call(helper(m, y.tag == OptionalInt ? "flua_dict_eq" : "flua_dict_eq_int"), {values[x.id], values[y.id]});
    } else if (s.action == DictionaryType || s.action == DictionaryMathType) {
      v = out.call(helper(m, s.action == DictionaryType ? "flua_dict_type" : "flua_dict_math_type"), {values[x.id]});
    } else if (s.action == DictionaryRead || s.action == DictionaryWrite || s.action == DictionaryLookup)
      v = lower_dictionary(out, s, values, storage);
    else if (s.action == BufferLength) v = lengths[s.buffer];
    else if (s.action == GrowingSize) v = out.call(helper(m, "flua_vector_size"), {builders[x.id]});
    else if (s.action == AppendValue) {
      auto tag = plan.growing[x.id].tag;
      const char *fn = tag == Float ? "flua_vector_float" : tag == Int ? "flua_vector_int" : "flua_vector_bool";
      out.call(helper(m, fn), {builders[x.id], values[y.id]});
    } else if (s.action == TakeArray) {
      storage[s.buffer] = out.call(helper(m, "flua_vector_take"), {builders[x.id]});
      lengths[s.buffer] = values[y.id];
    } else if (s.action == CreateArray) {
      auto &data = plan.buffers[s.buffer];
      lengths[s.buffer] = data.extent(out, values);
      storage[s.buffer] = data.allocate(out, values, lengths[s.buffer]);
    } else if (s.action == SortArray) {
      out.call(helper(m, "flua_array_sort"), {storage[s.buffer], lengths[s.buffer], out.integer(x.id)});
    } else if (s.action == MoveArray) {
      auto &range = plan.moves[x.id];
      out.call(helper(m, "flua_array_move"),
               {storage[s.buffer], storage[s.destination], ir.constant(Ty::I64, range.first), values[y.id],
                ir.constant(Ty::I64, range.dest), out.integer(plan.buffers[s.buffer].width())});
    } else if (s.action == ReadArray || s.action == WriteArray) {
      auto &buffer = plan.buffers[s.buffer];
      auto *ptr = buffer.address(ir, storage[s.buffer], values[x.id]);
      Ty ty = buffer.memory();
      if (s.action == ReadArray) v = ir.load(ty == Ty::I8 ? Ty::I32 : ty, ty, ptr);
      else ir.store(ty, ptr, values[y.id]);
    } else if (s.action == Literal) {
      if (s.literal.type == BC_BOOLEAN) v = out.integer(s.literal.integer != 0);
      if (s.literal.type == BC_INT) v = ir.constant(Ty::I64, s.literal.integer);
      if (s.literal.type == BC_FLOAT) {
        v = ir.make(Op::FConst, Ty::F64);
        v->fimm = s.literal.number;
      }
    } else if (s.action == InvokeFlow) {
      v = lower_flow(out, plan.flow_calls[x.id], flow_bodies, values);
    } else if (s.action == Invoke) {
      Ty ty = y.tag == Int ? Ty::I64 : Ty::F64;
      auto *&body = bodies[x.id * 2 + int(y.tag == Float)];
      if (!body) {
        String name = "lua_proto_" + std::to_string(x.id);
        String full = name + (ty == Ty::I64 ? "_i64" : "_f64");
        body = IR::find_function(out.m, full.c_str());
        if (!body) body = out.numeric_body(plan.functions.at(x.id), ty, name);
      }
      v = out.call(body, {values[y.id]});
    } else if (s.action == Calculate) {
      v = Arithmetic::lower(out, s.calc, values[x.id], values[y.id]);
    } else {
      auto *fn = helper(m, String(helper_name(s)));
      if (s.action == ArgAt) v = out.call(fn, {out.args[0], out.args[1], values[x.id]});
      else if (s.action == ArgCount) v = out.call(fn, {out.args[0]});
      else if (s.action == ArgType || s.action == TextLength || s.action == BooleanText)
        v = out.call(fn, {values[x.id]});
      else if (s.action == PrintRest) out.call(fn, {out.args[0], out.args[1], out.integer(x.id)});
      else out.call(fn, {});
    }
    values.push_back(v);
  }
  drops.release(out, storage, values.size());
  release_text(out, values);
  return values;
}

void Lowering::lower(IR::Module &m) const {
  m.global_uses_ready = false;
  m.main = function(m, "main", {Ty::I32, Ty::I64});
  Emitter out(m, m.main);
  lower_steps(out);
  if (auto *report = IR::find_function(m, "flua_profile_direct")) out.call(report, {out.integer(0)});
  out.ret(out.integer(0));
  out.done();
}

}
