#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  const char *name;
  unsigned word;
  int line;
  int a, b, c, k, bx, sj, sbx, vb, vc;
  int loop_end;
} BCIns;
typedef struct {
  const void *source;
  void *owner;
  BCIns *ops;
  int count, params, line, vararg, upvalues, vararg_table, stack, constants;
  int parent, child_slot;
  int *children;
  const char *name_hint;
  int env;
} BCProto;
typedef struct {
  void *state;
  BCProto *protos;
  int count;
  char *chunk;
  size_t length, capacity;
} BCProgram;

typedef enum { BC_INVALID, BC_NIL, BC_BOOLEAN, BC_INT, BC_FLOAT, BC_STRING } BCType;
typedef struct {
  BCType type;
  long long integer;
  double number;
  const char *bytes;
  size_t length;
} BCConstant;

typedef struct {
  const char *source;
  size_t length;
  int last_line;
  char short_source[60];
} BCDebug;
BCDebug bc_debug(const BCProto *p);
void bc_debug_source(BCDebug *d, const char *name);
int bc_dump_proto(const BCProto *p, int strip, BCConstant *result);
int bc_locals(const BCProto *p, int pc);
const char *bc_local_name(const BCProto *p, int index);
const char *bc_frame_local(const BCProto *p, int index, int pc);
const char *bc_call_name(const BCProto *p, int pc, const char **name);
int bc_hidden_varargs(const BCProto *p);
const char *bc_upvalue_name(const BCProto *p, int index);

BCConstant bc_constant(const BCProto *p, int index);
int bc_child(const BCProgram *program, int parent, int index);
int bc_capture(const BCProto *p, int upvalue);
int bc_write_end(const BCProto *p, const BCIns *i);
const char *bc_event(int tag);
int bc_compare(const BCConstant *x, const BCConstant *y);
BCConstant bc_fold(unsigned word, const BCConstant *x, const BCConstant *y);
BCConstant bc_number_string(const char *text, size_t size, int base, int exact);
BCConstant bc_math(const char *name, const BCConstant *x);
int bc_gc_value(int index, int value, int pointer_size);
const char *bc_memory_message(void);
const char *bc_pure_name(int id);
int bc_pure_id(int utf8, const char *name, size_t length);
int bc_byte_class(const char *bytes, size_t length, char *mask);
int bc_valid_utf8(const char *text, size_t length);
int bc_pure(int id, const BCConstant *args, int count, BCConstant *results, int limit);
int bc_format(const BCConstant *value, char *buffer);
void bc_show_operands(const BCProto *p, int pc);
int bc_dump(BCProgram *program, int strip);
int bc_load(BCProgram *program, const char *path, int binary, int expression);
int bc_load_script(BCProgram *program, const char *path, const char *bytes, size_t length, const char **diagnostic);
void bc_free(BCProgram *program);
#ifdef __cplusplus
}
#endif
