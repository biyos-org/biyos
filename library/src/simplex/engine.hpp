#pragma once

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/form/form.hpp"
#include "simplex/outcome.hpp"

#include <limits>

namespace biyos::simplex
{

struct Settings
{
    Index iterations = (std::numeric_limits<Index>::max)();
    Real threshold = 1e-2;
};

Outcome solve(const Form &form,
              Basis basis,
              const Registry &registry,
              const Lookup &lookup,
              const Deadline &deadline,
              Timing timing,
              Settings settings = {});

}
