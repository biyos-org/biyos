#pragma once

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"

#include <span>

namespace biyos::ipm
{

struct Outcome
{
    Iterate iterate;
    stopping::Report report;
    Index iterations = 0;
};

Outcome solve(Form &form,
              std::span<const Real> start,
              const Registry &registry,
              const Lookup &lookup,
              Stopping preset,
              const Deadline &deadline,
              Timing timing);

}
