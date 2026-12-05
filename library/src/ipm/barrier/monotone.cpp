#include "ipm/barrier/monotone.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/barrier/barrier.hpp"

#include <algorithm>
#include <cmath>

namespace biyos::ipm
{

namespace
{

Real decreased(Real mu, Real lowest) noexcept
{
    return (std::max)(lowest, (std::min)(Monotone::kLinear * mu, std::pow(mu, Monotone::kPower)));
}

}

Real Monotone::start() const noexcept
{
    return kStart;
}

Real Monotone::do_update(Real mu, const Subproblem &subproblem) noexcept
{
    const Real lowest = Tolerances::barrier_floor(kFloor * subproblem.threshold);
    Real next = decreased(mu, lowest);
    while (next < mu && error_of(subproblem, mu) <= kAccuracy * mu)
    {
        mu = next;
        next = decreased(mu, lowest);
    }
    return mu;
}

}
