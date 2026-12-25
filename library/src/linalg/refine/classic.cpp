#include "linalg/refine/classic.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/judge.hpp"
#include "linalg/residual/krylov.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"

#include <algorithm>
#include <span>

namespace biyos::linalg
{

void Classic::reserve(Index size, Index steps)
{
    judge_.reserve(size);
    krylov_.reserve(size, steps);
    previous_.assign(to_size(size), 0.0);
}

Refinement Classic::do_refine(const Operator &a,
                              const Inverse &inverse,
                              std::span<const Real> b,
                              std::span<Real> x,
                              const Settings &settings,
                              Residual &residual,
                              Timing timing)
{
    using Outcome = Refinement::Outcome;
    Refinement result{
        .steps = 0,
        .backward = residual.measure(a, b, x),
        .outcome = Outcome::Capped,
    };
    while (result.backward.worst() > settings.target)
    {
        if (result.steps == settings.cap)
        {
            return result;
        }
        std::ranges::copy(x, previous_.begin());
        residual.correct(inverse, x, timing);
        const Backward next = residual.measure(a, b, x);
        const Real now = result.backward.worst();
        if (!(next.worst() < now))
        {
            std::ranges::copy(previous_, x.begin());
            result.outcome = Outcome::Stalled;
            return result;
        }
        result.steps += 1;
        result.backward = next;
        if (next.worst() > settings.ratio * now)
        {
            result.outcome =
                next.worst() <= settings.target ? Outcome::Converged : Outcome::Stalled;
            return result;
        }
    }
    result.outcome = Outcome::Converged;
    return result;
}

Refinement Classic::do_settle(const Operator &a,
                              const Inverse &inverse,
                              std::span<const Real> b,
                              std::span<const Real> leeway,
                              std::span<Real> x,
                              const Settings &settings,
                              Residual &residual,
                              Timing timing)
{
    using Outcome = Refinement::Outcome;
    Refinement result = do_refine(a, inverse, b, x, settings, residual, timing);
    if (result.outcome == Outcome::Converged)
    {
        return result;
    }
    const Backward backward = residual.measure(a, b, x);
    judge_.aim(residual, b, leeway, settings.target);
    Judge::Verdict kept = judge_.verdict(backward, residual.values());
    Index steps = krylov_.width();
    while (kept.norm > judge_.stop() && steps == krylov_.width() && result.steps < settings.cap)
    {
        std::ranges::copy(x, previous_.begin());
        const Krylov::System system{a, inverse, residual.values(), judge_.units()};
        const Krylov::Limits limits{.stop = judge_.stop(), .steps = settings.cap - result.steps};
        steps = krylov_.run(system, limits, x, timing);
        const Judge::Verdict next = judge_.verdict(residual.measure(a, b, x), residual.values());
        if (!(next.norm < kept.norm))
        {
            std::ranges::copy(previous_, x.begin());
            break;
        }
        kept = next;
        result.steps += steps;
    }
    result.backward = kept.backward;
    const bool converged = kept.backward.worst() <= settings.target;
    const Outcome taken = converged ? Outcome::Converged : Outcome::Stalled;
    result.outcome = judge_.accepts(kept) ? taken : Outcome::Refused;
    return result;
}

}
