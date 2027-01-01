#pragma once

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/outcome.hpp"

#include <span>

namespace biyos::ipm
{

Outcome solve(Form &form,
              std::span<const Real> start,
              const Registry &registry,
              const Lookup &lookup,
              Stopping preset,
              const Deadline &deadline,
              Timing timing,
              Exit *referee);

}
