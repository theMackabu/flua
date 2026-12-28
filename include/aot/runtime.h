#pragma once

#include "frontend/libraries.h"
#include "scalar/paths.h"

namespace Flua {

IR::Module runtime(int level, const AOT::ProgramPlan &paths, const Libraries &libs, bool compat, bool bundle,
                   int profile, const Bundle &inputs, const String &key);

}
