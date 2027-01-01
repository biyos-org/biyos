#include "linalg/refine/none.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"

#include <span>

namespace biyos::linalg
{

bool Unrefined::refines() const noexcept
{
    return false;
}

void Unrefined::reserve(Index, Index) {}

Refinement Unrefined::do_refine(const Operator &a,
                                const Inverse &,
                                std::span<const Real> b,
                                std::span<Real> x,
                                const Settings &settings,
                                Residual &residual,
                                Timing)
{
    using Outcome = Refinement::Outcome;
    const Backward backward = residual.measure(a, b, x);
    const bool converged = backward.worst() <= settings.target;
    return {
        .steps = 0,
        .backward = backward,
        .outcome = converged ? Outcome::Converged : Outcome::Capped,
    };
}

}
