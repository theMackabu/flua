#pragma once

#include "aot/arithmetic.h"

namespace Flua::AOT::Scalar {

enum Tag {
  Unknown,
  Record,
  Int,
  Float,
  Bytes,
  Nil,
  Bool,
  Print,
  Protected,
  ExtendedProtected,
  Raise,
  Collect,
  Assert,
  SetMeta,
  GetMeta,
  RawGet,
  RawSet,
  RawLen,
  RawEqual,
  Require,
  Load,
  LoadFile,
  DoFile,
  Dump,
  Select,
  Debug,
  CellId,
  DebugInfo,
  DebugLocal,
  DebugSetLocal,
  DebugUp,
  DebugSetUp,
  DebugId,
  DebugJoin,
  DebugHook,
  DebugGetMeta,
  DebugSetMeta,
  StringLib,
  Utf8Lib,
  Pure,
  GMatch,
  GSub,
  Find,
  Match,
  Scanner,
  Utf8Codes,
  Utf8Iterator,
  IoLib,
  Stdin,
  Lines,
  FileLines,
  Stdout,
  Write,
  Flush,
  FileWrite,
  FileFlush,
  TableLib,
  Pack,
  Create,
  Unpack,
  Concat,
  Move,
  Insert,
  Remove,
  Sort,
  Coroutine,
  Thread,
  CoCreate,
  CoResume,
  CoYield,
  CoRunning,
  CoYieldable,
  CoStatus,
  CoClose,
  CoWrap,
  Wrapper,
  Closure,
  Table,
  Env,
  TypeOf,
  ToString,
  ToNumber,
  ToInteger,
  Math,
  Absolute,
  Sqrt,
  Floor,
  Ceil,
  Minimum,
  Maximum,
  MathType,
  MathCall,
  Args,
  Argument,
  OptionalInt,
  OptionalSpan,
  DictionaryKey,
  TextPtr,
  Owned,
  Span,
  Predicate,
  Rest,
  IPairs,
  Pairs,
  Next,
  Iterator
};

struct Value {
  Tag tag = Unknown;
  int id = -1;
  bool optional_text() const;
  bool optional() const;
  bool text() const;
  bool number() const;
  bool scalar() const;
};

enum Action {
  Parameter,
  Literal,
  Calculate,
  Invoke,
  InvokeFlow,
  Output,
  FlushOutput,
  Tab,
  Line,
  BeginLoop,
  BeginRegion,
  RegionValue,
  Carry,
  EndLoop,
  BufferLength,
  CreateArray,
  GrowingSize,
  AppendValue,
  TakeArray,
  MoveArray,
  SortArray,
  ReadArray,
  WriteArray,
  DictionaryRead,
  DictionaryLookup,
  DictionaryDefault,
  DictionaryType,
  DictionaryMathType,
  DictionaryEqual,
  DictionaryLength,
  DictionaryItem,
  DictionaryWrite,
  Branch,
  Alternate,
  Join,
  Merge,
  ArgAt,
  ArgCount,
  ArgType,
  TextLength,
  ScanLength,
  MatchBoundary,
  CloseLines,
  ScanView,
  Codepoint,
  OperateText,
  ReplacementCount,
  SearchPosition,
  CaptureSize,
  CompareValue,
  BooleanText,
  DefaultText,
  PrintRest
};

struct Step {
  Action action;
  Value x, y;
  BCConstant literal;
  Op test = Op::Eq;
  bool jump_true = false;
  Arithmetic::Kind calc = Arithmetic::Invalid;
  int buffer = -1;
  int destination = -1;
  int output = -1;
  int dictionary = -1;
  int key_case = 0;
  bool nonzero = false;
};

using Fields = UnorderedMap<String, Value>;

}
