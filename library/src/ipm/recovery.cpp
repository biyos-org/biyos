#include "ipm/recovery.hpp"

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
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
    Return(Restoration &brick,
           const Target &target,
           std::span<Real> x,
           std::span<Real> s,
           Timing timing)
        : brick_(brick), target_(target), x_(x), s_(s), timing_(timing)
    {
    }

    Ruling judge(const Iterate &iterate) override
    {
        brick_.recover(iterate, x_, s_, timing_);
        return {.accepted = reached(target_.line.measure(x_, s_), target_.goal)};
    }

  private:
    Restoration &brick_;
    const Target &target_;
    std::span<Real> x_;
    std::span<Real> s_;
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
      start_(engine_.iterate()), net_(parts_of(form_.counts())),
      x_(to_size(outer_.counts().variables)), s_(to_size(outer_.counts().slacks)), timing_(timing)
{
}

Resumed Recovery::run(const Entry &entry, Index first, const Target &target)
{
    form_.adopt(outer_);
    const Real mu = brick_.start(entry, start_);
    Return exit(brick_, target, x_, s_, timing_);
    return engine_.resume(start_, mu, first, exit);
}

void Recovery::recover(std::span<Real> x, std::span<Real> s)
{
    brick_.recover(engine_.iterate(), x, s, timing_);
}

stopping::Multipliers Recovery::multipliers() noexcept
{
    engine_.net(net_);
    return {.rows = engine_.iterate().lambda, .bounds = std::span(net_.x).first(x_.size())};
}

}
