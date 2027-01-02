#include "ipm/recovery.hpp"

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/restore/restore.hpp"
#include "ipm/utils/trial.hpp"

#include <cmath>
#include <span>
#include <vector>

namespace biyos::ipm
{

namespace
{

constexpr Real kShrink = 0.9;

Roles inner_roles(const Registry &registry, const Lookup &lookup, const Form &form, Timing timing)
{
    Roles roles = roles_of(registry, lookup, form, timing);
    roles.globalization = registry.make<Globalization>("filter", lookup);
    roles.restore = registry.make<Restoration>("none", lookup);
    return roles;
}

bool defined(const Measures &measures) noexcept
{
    return std::isfinite(measures.theta) && std::isfinite(measures.objective) &&
           std::isfinite(measures.barrier);
}

class Return final : public Exit
{
  public:
    Return(Restoration &brick, const Target &target, Iterate &point, Timing timing)
        : brick_(brick), target_(target), point_(point), timing_(timing)
    {
    }

    Ruling judge(const Iterate &iterate) override
    {
        brick_.recover(iterate, point_.x, point_.s, timing_);
        return {.accepted = reached(target_.line.measure(point_.x, point_.s), target_.goal)};
    }

    bool refutes(const Iterate &iterate) override
    {
        brick_.recover(iterate, point_.x, point_.s, timing_);
        brick_.multipliers(iterate, point_);
        return target_.referee != nullptr && target_.referee->refutes(point_);
    }

  private:
    Restoration &brick_;
    const Target &target_;
    Iterate &point_;
    Timing timing_;
};

}

bool reached(const Measures &measures, const Goal &goal)
{
    return defined(measures) && measures.theta <= kShrink * goal.theta &&
           goal.globalization.acceptable(measures, goal.mu);
}

Recovery::Recovery(Inner inner,
                   const Registry &registry,
                   const Lookup &lookup,
                   Stopping preset,
                   const Deadline &deadline,
                   Timing timing)
    : brick_(inner.brick), outer_(inner.outer),
      form_(Form::build(inner.problem, inner.outer, lookup, timing)),
      engine_(form_,
              inner_roles(registry, lookup, form_, timing),
              registry,
              lookup,
              preset,
              stopping::restoration_slots_of(preset),
              deadline,
              timing),
      start_(engine_.iterate()), reached_(outer_.counts(), Blocks(outer_).size()),
      rows_(reached_.lambda.size()), residual_(rows_.size()), timing_(timing)
{
}

Resumed Recovery::run(const Entry &entry, Span span, const Target &target)
{
    form_.adopt(outer_);
    const Real mu = brick_.start(entry, start_);
    Return exit(brick_, target, reached_, timing_);
    Resumed resumed = engine_.resume(start_, mu, span, exit);
    while (resumed.descended)
    {
        span.first = resumed.last;
        resumed = engine_.resume(start_, again(entry.mu), span, exit);
    }
    return resumed;
}

Real Recovery::again(Real mu)
{
    recover(reached_.x, reached_.s);
    multipliers(reached_);
    outer_.rows(reached_.x, rows_, timing_);
    primal(outer_, rows_, reached_.s, residual_);
    return brick_.start({.point = reached_, .residual = residual_, .mu = mu}, start_);
}

void Recovery::recover(std::span<Real> x, std::span<Real> s)
{
    brick_.recover(engine_.iterate(), x, s, timing_);
}

void Recovery::multipliers(Iterate &outer)
{
    brick_.multipliers(engine_.iterate(), outer);
}

}
