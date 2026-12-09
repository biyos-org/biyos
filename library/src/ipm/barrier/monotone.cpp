#include "ipm/barrier/monotone.hpp"

#include "core/numbers.hpp"
#include "ipm/barrier/barrier.hpp"

namespace biyos::ipm
{

Real Monotone::start() const noexcept
{
    return kStart;
}

Real Monotone::do_update(Real mu, const Subproblem &subproblem, Probe &) noexcept
{
    return decrease(mu, subproblem);
}

}
