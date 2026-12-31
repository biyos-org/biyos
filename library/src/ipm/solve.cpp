#include "ipm/solve.hpp"

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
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
              Exit *referee)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "engine");
    Engine engine(form,
                  roles_of(registry, lookup, form, timing),
                  registry,
                  lookup,
                  preset,
                  stopping::slots_of(preset),
                  deadline,
                  timing);
    return engine.run(start, referee);
}

}
