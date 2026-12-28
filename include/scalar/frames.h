#pragma once

#include "scalar/values.h"

namespace Flua::AOT::Scalar {

struct Plan;

struct Cell {
  Value *slot;
  Value saved;
  Value &get();
};

struct Lambda {
  int proto;
  Vec<int> cells;
  Value source;
  bool stripped = false;
};

struct Frame {
  Vec<Value> regs;
  Vec<int> open;
  Vec<Cell> &bindings;
  explicit Frame(Vec<Cell> &b);
  int capture(int slot);
  void close(int from);
  ~Frame();
};

struct FrameInfo {
  int pc = -1;
  bool known = false, tail = false;
  const BCProto *caller = nullptr;
  int site = -1;
};

using CloseList = Vec<Pair<int, Value>>;

struct Paused {
  enum ResumeAt { CallSite, WriteValue, Ignore, Test, ProtectedCall, Concat };
  int id, pc, dest, wanted;
  ResumeAt kind;
  Vec<Value> args, registers;
  Vec<int> open;
  CloseList closing;
  Value handler;
  FrameInfo info;
};

struct Task {
  enum Phase { Ready, Active, Suspended, LastYield, Finished, Failed };
  int closure;
  Phase phase = Ready;
  Vec<Paused> frames;
  Vec<Value> yielded;
  Value failure;
  Vec<Value> cleanup;
  Vec<Pair<int, Value>> initial_captures;
  Vec<Value> initial_args;
};

struct Activation;

struct ResumeBoundary {
  ResumeBoundary *&top;
  ResumeBoundary *previous;
  Activation *caller;
  int task;
  const Vec<Paused> &saved;
  size_t next = 0;

  ResumeBoundary(ResumeBoundary *&top, Activation *caller, int task, const Vec<Paused> &saved);
  ~ResumeBoundary();
};

struct ErrorScope {
  Plan &plan;
  CloseList &closing;
  ~ErrorScope();
};

struct Activation : FrameInfo {
  Activation *&top;
  Activation *previous;
  Activation *parent = nullptr;
  int closure;
  const BCProto &proto;
  Frame &frame;
  const Vec<Value> &args;
  const CloseList &closing;

  Activation(Activation *&top, int id, const BCProto &p, Frame &frame, const Vec<Value> &args, const CloseList &closing,
             const BCProto *caller);
  ~Activation();
};

}
