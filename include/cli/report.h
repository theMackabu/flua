#pragma once

#include "flow/specialize.h"
#include "frontend/libraries.h"
#include "scalar/paths.h"

namespace Flua {

const char *json_bool(bool b);

String quoted(StringView text);

const char *runtime_mode(bool direct, const Libraries &libs);

void report(const Bundle &bundle, const AOT::ProgramPlan &paths, const Libraries &libs, bool loader,
            const AOT::Specializations &specs, bool forced, const String &key);

void explain(const Bundle &bundle, const AOT::ProgramPlan &paths, const Libraries &libs,
             const AOT::Specializations &specs, const AOT::Feedback &feedback, bool loader, bool aot_only, bool compat);

}
