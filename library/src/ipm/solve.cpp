#include "ipm/solve.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/relaxation.hpp"
#include "ipm/outcome.hpp"
#include "ipm/spread.hpp"
#include "ipm/start/start.hpp"
#include "ipm/utils/progress.hpp"

#include <algorithm>
#include <span>
#include <utility>
#include <vector>

namespace biyos::ipm
{

namespace
{

struct Setting
{
    const Registry &registry;
    const Lookup &lookup;
    Stopping preset;
    const Deadline &deadline;
    Timing timing;
};

Outcome attempt(Form &form, const Departure &departure, Exit *referee, const Setting &setting)
{
    const auto &[registry, lookup, preset, deadline, timing] = setting;
    Engine engine(form,
                  roles_of(registry, lookup, form, timing),
                  registry,
                  lookup,
                  preset,
                  stopping::slots_of(preset),
                  deadline,
                  timing);
    return engine.run(departure.start, departure.first, referee);
}

bool open(const Outcome &outcome) noexcept
{
    return outcome.share <= 1.0;
}

Outcome spread(const Form &form,
               const Outcome &missed,
               Real level,
               Exit *referee,
               const Setting &setting)
{
    const Timing timing = setting.timing;
    const Timer timer(timing.stream, timing.tree, "ipm", "spread");
    inform(timing.stream, "the sides move within the feasibility tolerance and the solve restarts");
    Form wide = form.spread(level, setting.lookup);
    Spread exit(form, wide, referee);
    std::vector<Real> start(form.original().variables.own.size());
    form.expand(missed.iterate.x, start);
    Outcome outcome = attempt(wide,
                              {.start = start, .first = missed.iterations + 1},
                              referee != nullptr ? &exit : nullptr,
                              setting);
    outcome.iterate = exit.narrowed(outcome.iterate);
    return outcome;
}

bool answered(const Outcome &outcome, Exit *referee)
{
    if (outcome.report.claim == Claim::None)
    {
        const Ruling ruling = referee == nullptr ? Ruling{} : referee->judge(outcome.iterate);
        return ruling.accepted || ruling.excused;
    }
    return outcome.report.status != TerminationStatus::LocallyInfeasible &&
           outcome.report.status != TerminationStatus::Infeasible;
}

}

Outcome resumed(Outcome held, const Outcome &last)
{
    held.iterations = last.iterations;
    stopping::adopt_limits(held.report, last.report);
    if (const stopping::Check *limit = stopping::limit_of(held.report))
    {
        held.report.status = limit->status;
        held.stuck.clear();
    }
    return held;
}

namespace
{

Outcome reopened(const Form &form, Outcome outcome, Exit *referee, const Setting &setting)
{
    Real level = 0.0;
    while (open(outcome) && 1.0 - level > kRelaxation)
    {
        level = 0.5 * ((std::max)(level, outcome.share) + 1.0);
        Outcome next = spread(form, outcome, level, referee, setting);
        if (!outcome.stuck.empty() && !answered(next, referee))
        {
            return resumed(std::move(outcome), next);
        }
        outcome = std::move(next);
    }
    return outcome;
}

}

Outcome solve(Form &form,
              const Departure &departure,
              const Registry &registry,
              const Lookup &lookup,
              Stopping preset,
              const Deadline &deadline,
              Timing timing,
              Exit *referee)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "engine");
    const Setting setting{.registry = registry,
                          .lookup = lookup,
                          .preset = preset,
                          .deadline = deadline,
                          .timing = timing};
    Outcome outcome = reopened(form, attempt(form, departure, referee, setting), referee, setting);
    if (!outcome.stuck.empty())
    {
        warn(timing.stream, outcome.stuck);
    }
    return outcome;
}

std::vector<Real> opening(const Form &form,
                          std::span<const Real> start,
                          const Registry &registry,
                          const Lookup &lookup,
                          Timing timing)
{
    Iterate iterate(form.counts(), Blocks(form).size());
    registry.select<Start>(lookup)->point(form, start, iterate, timing);
    std::vector<Real> x(form.original().variables.own.size());
    form.expand(iterate.x, x);
    return x;
}

}
