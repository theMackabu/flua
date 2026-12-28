#include "scalar/plan.h"

namespace Flua::AOT::Scalar {

Value &Cell::get() {
  return slot ? *slot : saved;
}

Frame::Frame(Vec<Cell> &b) : regs(256), open(256, -1), bindings(b) {}

Frame::~Frame() {
  close(0);
}

int Frame::capture(int slot) {
  if (open[slot] < 0) {
    open[slot] = int(bindings.size());
    bindings.push_back({&regs[slot], {}});
  }
  return open[slot];
}

void Frame::close(int from) {
  for (int k = from; k < 256; k++)
    if (open[k] >= 0) {
      Cell &cell = bindings[open[k]];
      cell.saved = regs[k];
      cell.slot = nullptr;
      open[k] = -1;
    }
}

bool Plan::capture(Frame &frame, int parent, int child, Value &result) {
  if (child < 0) return false;
  const auto &p = program->protos[child];
  Lambda closure{child, {}};
  closure.source = closures[parent].source;
  closure.stripped = closures[parent].stripped;
  for (int u = 0; u < p.upvalues; u++) {
    int slot = bc_capture(&p, u);
    if (slot >= 0) closure.cells.push_back(frame.capture(slot));
    else {
      if (~slot >= int(closures[parent].cells.size())) return false;
      closure.cells.push_back(closures[parent].cells[~slot]);
    }
  }
  result = {Closure, int(closures.size())};
  closures.push_back(std::move(closure));
  return true;
}

}
