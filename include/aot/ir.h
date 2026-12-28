#pragma once

#include "frontend/bytecode.h"
#include "ir/builder.h"

namespace Flua {

namespace IR = Ftl::IR;
using IR::IRBuilder;
using IR::Op;
using IR::Ty;
namespace AOT {
using Node = IR::Inst;
using BB = IR::Block;
}

}
