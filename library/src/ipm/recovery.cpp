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
    Return(Restoration &brick, Form &outer, const Target &target, Landing &landing, Timing timing)
        : brick_(brick), outer_(outer), target_(target), landing_(landing), timing_(timing)
    {
    }

    Ruling judge(const Iterate &iterate) override
    {
        Iterate &point = landing_.point;
        brick_.recover(iterate, point.x, point.s, timing_);
        return {.accepted = reached(target_.line.measure(point.x, point.s), target_.goal)};
    }

    bool refutes(const Iterate &iterate) override
    {
        Iterate &point = landing_.point;
        brick_.recover(iterate, point.x, point.s, timing_);
        brick_.multipliers(iterate, point);
        return target_.referee != nullptr && target_.referee->refutes(point);
    }

    Proof prove(const Iterate &iterate) override
    {
        auto &[point, values] = landing_;
        if (refutes(iterate))
        {
            return Proof::Global;
        }
        outer_.evaluate(point.x, values, timing_);
        const Evidence evidence = target_.recorder.evidence(values, point, timing_);
        const Proof proof = evidence.proof();
        if (proof == Proof::Open)
        {
            brick_.recentre(iterate, evidence.excess());
        }
        return proof;
    }

  private:
    Restoration &brick_;
    Form &outer_;
    const Target &target_;
    Landing &landing_;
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
      start_(engine_.iterate()),
      landing_{.point = Iterate(outer_.counts(), Blocks(outer_).size()), .values = outer_.values()},
      rows_(landing_.point.lambda.size()), residual_(rows_.size()), timing_(timing)
{
}

Resumed Recovery::run(const Entry &entry, Span span, const Target &target)
{
    form_.adopt(outer_);
    const Real mu = brick_.start(entry, start_);
    Return exit(brick_, outer_, target, landing_, timing_);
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
    Iterate &point = landing_.point;
    recover(point.x, point.s);
    multipliers(point);
    outer_.rows(point.x, rows_, timing_);
    primal(outer_, rows_, point.s, residual_);
    return brick_.start({.point = point, .residual = residual_, .mu = mu}, start_);
}

void Recovery::recover(std::span<Real> x, std::span<Real> s)
{
    brick_.recover(engine_.iterate(), x, s, timing_);
}

const Landing &Recovery::land()
{
    auto &[point, values] = landing_;
    recover(point.x, point.s);
    outer_.values_at(point.x, values, timing_);
    return landing_;
}

void Recovery::multipliers(Iterate &outer)
{
    brick_.multipliers(engine_.iterate(), outer);
}

}
