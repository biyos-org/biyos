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
#include <vector>

namespace biyos::ipm
{

struct Departure
{
    std::span<const Real> start;
    Index first = 0;
};

Outcome solve(Form &form,
              const Departure &departure,
              const Registry &registry,
              const Lookup &lookup,
              Stopping preset,
              const Deadline &deadline,
              Timing timing,
              Exit *referee);

std::vector<Real> opening(const Form &form,
                          std::span<const Real> start,
                          const Registry &registry,
                          const Lookup &lookup,
                          Timing timing);

Outcome resumed(Outcome held, const Outcome &last);

}
