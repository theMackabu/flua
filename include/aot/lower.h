#pragma once

#include "flow/specialize.h"
#include "frontend/bundle.h"

namespace Flua::AOT {

void lower(IR::Module &m, const Bundle &bundle, Specializations &specs, bool synchronous, bool speed);

void use_script_argv(IR::Module &m);

void list(const BCProgram &program);

}
