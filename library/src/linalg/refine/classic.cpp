#include "linalg/refine/classic.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"

#include <algorithm>
#include <span>

namespace biyos::linalg
{

void Classic::reserve(Index size)
{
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

}
