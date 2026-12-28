#pragma once

#include "frontend/bundle.h"
#include "scalar/arrays.h"
#include "scalar/flow.h"
#include "scalar/frames.h"
#include "scalar/inputs.h"
#include "scalar/loops.h"
#include "scalar/text.h"

namespace Flua::AOT::Scalar {

struct Plan {
  Vec<Step> steps;
  Vec<Fields> tables;
  UnorderedMap<int, int> array_capacity;
  UnorderedMap<int, Numeric> functions;
  const BCProgram *program = nullptr;
  const BCIns *stopped = nullptr;
  int stopped_proto = -1, stopped_pc = -1;
  const char *stop_reason = nullptr;
  String missing_global;
  bool direct = false;
  bool retryable = false;
  int expansion_limit = 0, expanded_loops = 0, attempts = 1;
  int budget = 32768;
  int backedges = 0;
  Vec<FieldInput> field_inputs;
  Vec<Value> results;

  Vec<Cell> bindings;
  Vec<Lambda> closures;
  Vec<int> calling;

  const Bundle *bundle = nullptr;
  UnorderedMap<String, Value> loaded;
  int script_loads = 0;
  UnorderedMap<int, Dumped> dumped;

  Vec<Assumption> assumptions;
  Request request;
  bool split_input = false;
  bool maybe_missing = false;
  i64 optional_index = 0;
  int integer_parses = 0;

  Vec<Vec<char>> strings;
  size_t string_bytes = 0;
  int pure_calls = 0;
  size_t folded_input = 0;

  UnorderedMap<int, int> meta;
  UnorderedMap<int, int> weak_modes;
  bool observes_liveness = false, closing_gc = false;
  int weak_tables = 0;
  Vec<int> finalizers;
  int meta_calls = 0;

  Vec<ArrayMove> moves;
  int array_sorts = 0;

  Vec<Task> tasks;
  int running = -1, suspensions = 0;
  bool in_close = false;
  ResumeBoundary *resuming = nullptr;

  bool gc_running = true, generational = true;
  int gc_operations = 0;
  int gc_params[6] = {-1, -1, -1, -1, -1, -1};
  int protection = 0, nonyielding = 0;
  bool raised = false;
  Value exception;
  Vec<Value> unwinding;

  int traced_collections = 0, cleared_weak_entries = 0, collected_finalizers = 0;
  int traced_threads = 0, traced_callers = 0;
  bool rooted_shutdown = false;

  int reflection_calls = 0;
  int frame_queries = 0, local_writes = 0, suspended_queries = 0;
  bool saw_cell_id = false;
  Activation *live_frame = nullptr;

  Vec<Loop> loops;
  size_t stack_bytes = 0;
  int carried_fields = 0;
  UnorderedSet<int> ended_tables;
  UnorderedSet<int> value_records;
  int replacements = 0;

  Vec<Buffer> buffers;
  size_t heap_bytes = 0, dynamic_buffers = 0, boolean_buffers = 0;

  Vec<RowLayout> layouts;
  UnorderedMap<int, int> row_arrays;
  UnorderedMap<int, RowView> row_views;

  int affine_accesses = 0;

  Vec<Growing> growing;
  UnorderedMap<int, LengthRead> length_reads;

  int current_loop = -1;
  int isolated_loop = -1;
  int proven_helpers = 0;

  UnorderedSet<int> ordinary_tables;
  UnorderedMap<int, int> dictionaries;
  int dictionary_reductions = 0;

  Vec<Scan> scans;
  Vec<Borrow> borrows;
  size_t unicode_scans = 0, sequence_scans = 0, line_streams = 0;

  Vec<Replacement> substitutions;

  Vec<Search> searches;
  UnorderedMap<int, int> match_group;

  int fused_generators = 0, fused_resumes = 0;

  int field_merges = 0, branch_depth = 0;

  Vec<FlowBody> flows;
  Vec<FlowCall> flow_calls;

  Vec<Backedge> backedges_ir;

  Vec<TextOperation> text_ops;
  Vec<int> text_drops, text_next;
  int byte_checks = 0;
  int owned_texts = 0, length_only = 0;
  Vec<u8> text_needed;
  UnorderedSet<int> utf8_values;

  Vec<Vec<Value>> output_parts;
  Vec<u8> streamed;
  int streamed_count = 0;

  int call_depth = 0;

  Plan() = default;

  bool exhausted() const;
  explicit Plan(const Bundle &units, bool force_runtime, const Vec<Assumption> &facts = {});
  Plan(const Bundle &units, int limit, const Vec<Assumption> &facts);
  Plan(const BCProgram &bc, int index, const Vec<Input> &inputs, unsigned mask);
  void analyze();
  Value literal(BCConstant k);
  Value integer(i64 n);
  Value emit(Action op, Value x, Value y, Tag type);
  const BCConstant *known(Value v) const;

  bool capture(Frame &frame, int parent, int child, Value &result);

  int make_chunk(int proto);
  int make_chunk(int proto, Value env, Value source, bool stripped);
  bool script_call(Tag fn, const Vec<Value> &r, int a, int end, Vec<Value> &results, int thread);
  bool import_module(Value name, Vec<Value> &result);
  bool varargs(const BCProto &p, const Vec<Value> &args, Value &dest);
  bool get_vararg(const BCProto &p, const Vec<Value> &args, Value key, Value &value);
  bool unpack_varargs(const BCProto &p, const BCIns &i, const Vec<Value> &args, Vec<Value> &r, int &top);

  bool argument_in_range(Value index) const;
  Value argument_at(Value index);
  bool immutable_argument(Value text, i64 &index) const;
  bool input_memory_error(Value text, bool &matches);
  bool parse_number(Value text, bool exact, Value &result, int radix = 0);
  bool limit_input(Value value, i64 maximum);
  bool lower_input(Value v, i64 minimum);
  bool has_input_guards() const;

  Value bytes(StringView s);
  Value boolean(bool b);
  bool truth(Value v) const;
  static bool table_type(Tag tag);
  static const char *type_name(Tag tag);
  bool append(String &text, Value v, bool tostring = false);
  bool builtin(Value obj, Value key, Value &result);
  bool pure_call(Tag fn, Value x, Value &result);
  bool comparison(StringView op, Value x, Value y, bool &cond) const;
  static Ty native_ty(Value v);
  bool nonzero(Value x) const;
  bool calculate(Arithmetic::Kind k, Value x, Value y, Value &result);
  bool arithmetic(const BCIns &i, Value x, Value y, Value &result);
  bool fold_builtin(int id, const Vec<Value> &regs, int first, int end, Vec<Value> &results);

  bool read_input(Value object, int key, Value &dest) const;
  bool raw_field(Value object, Value key, Value &value, bool store, bool carried = false);

  bool weak_entry(int mode, const String &key, Value value);
  Value raw_method(Value object, const char *name) const;
  bool set_meta(Value object, Value mt, bool ignore_lock = false);
  bool meta_result(Value method, Vec<Value> args, Value &dest, bool restricted, int thread = -1);
  bool method_callable(Value method) const;
  bool call_table(Value object, const Vec<Value> &regs, int first, int end, Vec<Value> &results, int thread);
  bool field(Value object, Value key, Value &value, bool store, bool restricted = false, int thread = -1);
  bool meta_binary(const char *name, Value left, Value right, Value &dest, bool restricted, int thread = -1);
  bool meta_compare(StringView op, Value left, Value right, bool &answer, Value &dynamic, bool restricted,
                    int thread = -1);
  bool concat_values(Vec<Value> &r, int base, int &count, bool restricted, int thread);
  bool meta_builtin(Tag fn, const Vec<Value> &r, int a, int end, Vec<Value> &returns, bool restricted);
  bool stringify_object(Value object, Value &dest, bool restricted);

  bool move_buffer(int from, Value to, i64 first, Value last, i64 dest);
  bool sort_order(Value cmp, bool &descending) const;
  bool table_builtin(Tag fn, const Vec<Value> &r, int a, int end, Vec<Value> &result);

  bool close_values(CloseList &list, int from);
  bool resume(int index, Vec<Value> values, Vec<Value> &returns, bool wrap);
  bool coroutine_call(Value fn, const Vec<Value> &reg, int a, int end, Vec<Value> &returns);
  bool suspended(int thread) const;
  bool park(int thread, int id, const Vec<Value> &args, Frame &scope, CloseList &closing, int pc, int dest, int wanted,
            Paused::ResumeAt kind);
  bool yield_values(int thread, const Vec<Value> &regs, int from, int end);
  bool restore(Paused &frame, Frame &scope, CloseList &closing, const Vec<Value> &reply, int &pc, int &top);

  bool register_close(CloseList &closing, int slot, Value value);
  bool next_pair(Value table, Value previous, Vec<Value> &results);
  bool iterator_call(Tag fn, const Vec<Value> &regs, int a, int end, Vec<Value> &results, bool restricted, int thread);

  bool collect(const Vec<Value> &r, int a, int end, Vec<Value> &returns, bool discarded = false,
               bool direct_call = false);
  bool run_finalizers(const Vec<int> &pending);
  void remember_closes(CloseList &closing);
  bool finish_closes(Vec<Value> &pending, Value reason);
  bool raise(const Vec<Value> &r, int a, int end, const BCProto *caller, int line);
  bool normalize_error(Value &object);
  bool finish_protected(bool ok, Value handler, const Vec<Value> &reply, Vec<Value> &returns);
  bool protected_call(bool extended, const Vec<Value> &r, int a, int end, Vec<Value> &returns, int thread);

  bool visible_roots() const;
  bool collection_boundary(int id, const BCProto &p, int pc, const Vec<Value> &regs);
  bool full_collection(const Vec<Value> &regs, int top, bool direct_call);

  bool closure_info(Value f, StringView options, Vec<Value> &results, const FrameInfo *site = nullptr);
  bool frame_local(int closure, int pc, const Vec<Value> &args, Vec<Value> &regs, const Vec<int> &open,
                   const CloseList &closing, bool store, i64 index, Value replacement, Vec<Value> &results);
  bool reflect(Tag fn, const Vec<Value> &r, int a, int end, Vec<Value> &results, const BCProto *caller);

  bool ambiguous_identity(Value a, Value b) const;
  void open_record(Loop &loop, int slot, Value &value);
  bool close_record(Loop &loop, int slot, Value &value);
  void open_fields(const BCProto &p, int pc, int end, Loop &loop);
  bool loop_store(int active, Value table, Value key, Value value);
  int virtual_length(Value object) const;
  bool forward(Value step) const;
  bool positive_index(Value index, int active) const;
  bool start_loop(int caller, const BCProto &p, int &pc, Vec<Value> &r, int &active);
  void open_loop(const BCProto &p, int pc, Vec<Value> &r, int &active, int end, bool dynamic, bool iterator);
  bool start_iterator(const BCProto &p, int &pc, Vec<Value> &r, int &active);
  bool advance_loop(const BCIns &i, int &pc, Vec<Value> &r);
  bool end_loop(int pc, Vec<Value> &r, int &active);

  int buffer_id(int table) const;
  int length(Value table) const;
  bool sequence_size(Value t, Value &result);
  int outer_loop(int active) const;
  void observe(int active, Value table);
  static Tag storage_type(Value item);
  bool add_buffer(Buffer data, int outer);
  bool array_access(int active, Value table, Value key, Value &item, bool store);
  bool array_element(int active, Value table, Value key, Value &item, bool store, int id);
  bool reduction(const BCProto &p, const Vec<Value> &regs, int first, int end) const;

  bool row_field(int id, const String &name, Value &value, bool store);
  bool create_columns(int active, int table, Value key, Value item, const Buffer &shape);
  bool row_at(int table, Value key, Value &item);

  bool same_extent(const Buffer &data, Value candidate) const;
  bool index_term(Value v, int factor, int active, const Buffer &data, IndexForm &form, int depth) const;
  bool upper_gap(Value high, int parent, const Buffer &data, i64 &gap, int depth = 0);
  bool prove_subscript(int active, Value key, const Buffer &data);

  int growing_id(int table) const;
  int start_growing(int active, Value table);
  Value growing_size(int id, int active);
  bool append_element(int slot, int active, Value value, Value index);
  bool finish_growing(int slot);

  bool external_object(int table) const;
  bool isolated_operation(Tag tag) const;
  bool simple_helper(const BCProto &p) const;
  bool loop_call(const Vec<Value> &r, int a, int end, Vec<Value> &results, int thread);

  bool independent_reductions(const BCProto &p, int first, int stop, int base, const Vec<Value> &regs, int count);
  bool start_dictionary(const BCProto &p, int pc, Vec<Value> &regs, int &active);
  bool dictionary_access(Value object, Value key, Value &item, bool store, const BCProto &p, int &pc, int active);
  Value integer_default(const BCProto &p, int pc);

  bool make_lines(Tag fn, const Vec<Value> &r, int a, int end, Vec<Value> &results);
  bool parse_pattern(StringView pattern, Scan &scan);
  bool make_scan(const Vec<Value> &r, int a, int end, Vec<Value> &results);
  static Borrow borrow_info(const Scan &scan, const Scan::Capture &group);
  bool start_scan(const BCProto &p, int pc, Vec<Value> &r, int &active);

  bool substitute(const Vec<Value> &r, int a, int end, Vec<Value> &results);

  bool search_call(const Vec<Value> &r, int a, int end, int wanted, Vec<Value> &results);
  bool consume_search(const Vec<Value> &regs, int a, int first, int end, Vec<Value> &results);
  Value default_capture(Value maybe, Value literal);

  int generator_loop(Value wrapper) const;
  bool producer_op(int id, const BCProto &p, int &pc, Vec<Value> &g, bool after);
  bool fuse_generator(const BCProto &consumer, int pc, Vec<Value> &r, int &active);
  bool producer_body(int id, const BCProto &p, int prep, Vec<Value> &g, Loop &loop, Vec<Value> &r, int first,
                     int wanted);
  bool same_bound(Value left, Value right) const;
  bool resume_site(int caller, const BCProto &p, int pc, int end, const Vec<Value> &regs, Drive &drive);
  bool fuse_resume(const BCProto &consumer, int &pc, int end, Vec<Value> &r, int &active, bool dynamic,
                   const Drive &drive);

  bool call_flow(int id, const Vec<Value> &regs, int first, int end, Vec<Value> &returns);

  bool numeric_region(const BCProto &p, int &pc, Vec<Value> &regs);

  static bool text_result(TextKind kind);
  Value text_op(TextKind kind, Value a, Value b, Value c);
  bool as_text(Value x, Value &result);
  bool concat(const Vec<Value> &regs, int from, int count, Value &result);
  Value join_parts(Vec<Value> &parts);
  bool byte_in_range(Value text, Value index) const;
  bool bounded_digits(Value text, int depth = 0);
  bool prove_utf8(Value s, int depth = 0);
  bool checked_byte(const Vec<Value> &regs, int a, int end, Vec<Value> &results);
  bool text_call(int id, const Vec<Value> &regs, int first, int end, Vec<Value> &results);
  bool schedule_text_drops();

  bool format_item(int id, StringView spec, Value value, Value &result);
  bool format_text(int id, const Vec<Value> &regs, int first, int end, Vec<Value> &results);

  bool write_stdout(const Vec<Value> &r, int first, int end);
  void plan_outputs();

  Value predicate(Op condition, Value x, Value y, bool invert = false);
  bool compare_value(StringView op, Value x, Value y, const BCProto &p, int &pc, Vec<Value> &r, Diamond &branch);
  bool use_predicate(Value cond, const BCProto &p, int &pc, Vec<Value> &r, Diamond &branch);

  bool decline(const char *reason);
  const char *call_reason(const Vec<Value> &r, int a, int end, bool restricted) const;
  const char *reason() const;

  bool call(const Vec<Value> &regs, int a, int end, Vec<Value> &results, bool restricted, bool in_loop = false,
            int thread = -1, const BCProto *caller = nullptr, int line = 0);

  bool frame(int id, const Vec<Value> &args, Vec<Value> &results, int thread = -1, const Vec<Value> *reply = nullptr,
             Paused *paused = nullptr, const BCProto *caller = nullptr, bool thread_entry = false);
};

}
