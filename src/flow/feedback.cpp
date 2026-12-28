#include "flow/feedback.h"
#include "support/common.h"
#include "support/hash.h"

namespace Flua::AOT {

String Feedback::identify(const Bundle &bundle) {
  Ftl::Hasher hash;
  hash.field("flua-samples-v1");
  for (const auto &u : bundle.units)
    hash.field(u.name).add_u64(u.kind).add_u64(u.bc.count);
  for (auto &p : bundle.protos) {
    hash.add_u64(p.count)
      .add_u64(p.stack)
      .add_u64(p.params)
      .add_u64(p.vararg)
      .add_u64(p.vararg_table)
      .add_u64(p.upvalues)
      .add_u64(p.constants);
    for (int j = 0; j < p.upvalues; j++)
      hash.add_u64(bc_capture(&p, j));
    for (int j = 0; j < p.count; j++)
      hash.add_u64(p.ops[j].word);
    for (int j = 0; j < p.constants; j++) {
      auto v = bc_constant(&p, j);
      hash.add_u64(v.type);
      if (v.type == BC_STRING) hash.field(StringView(v.bytes, v.length));
      else if (v.type == BC_FLOAT) {
        u64 bits;
        std::memcpy(&bits, &v.number, 8);
        hash.add_u64(bits);
      } else hash.add_u64(v.integer);
    }
  }
  return hash.finish().hex();
}

Vec<unsigned> Feedback::preferred(int index, int pc, size_t count) const {
  Vec<unsigned> result;
  for (auto hint : hints)
    if (hint.function == index && hint.pc == pc && hint.count == count && result.size() < 4)
      result.push_back(hint.mask);
  return result;
}

}
