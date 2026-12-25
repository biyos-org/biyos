#include "ipm/newton/stacked.hpp"

#include "core/numbers.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/newton/scaling.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <span>

namespace biyos::ipm::newton
{

void right_side(const Residuals &residuals, Real mu, Scaling &scaling, std::span<Real> b)
{
    const std::span<Real> bx = b.first(residuals.dual.x.size());
    const std::span<Real> bs = b.subspan(bx.size(), residuals.dual.s.size());
    std::ranges::transform(residuals.dual.x, bx.begin(), std::negate<>());
    std::ranges::transform(residuals.dual.s, bs.begin(), std::negate<>());
    std::ranges::copy(residuals.primal, b.subspan(bx.size() + bs.size()).begin());
    scaling.subtract(mu, bx, bs);
}

void stack(const Iterate &direction, std::span<Real> y)
{
    const std::size_t n = direction.x.size();
    const std::size_t ns = direction.s.size();
    std::ranges::copy(direction.x, y.begin());
    std::ranges::copy(direction.s, y.subspan(n).begin());
    std::ranges::copy(direction.lambda, y.subspan(n + ns).begin());
}

void stack(const Residuals &residuals, std::span<Real> y)
{
    const std::size_t n = residuals.dual.x.size();
    const std::size_t ns = residuals.dual.s.size();
    std::ranges::copy(residuals.dual.x, y.begin());
    std::ranges::copy(residuals.dual.s, y.subspan(n).begin());
    std::ranges::copy(residuals.primal, y.subspan(n + ns).begin());
}

void unstack(std::span<const Real> y, Iterate &direction)
{
    const std::size_t n = direction.x.size();
    const std::size_t ns = direction.s.size();
    std::ranges::copy(y.first(n), direction.x.begin());
    std::ranges::copy(y.subspan(n, ns), direction.s.begin());
    std::ranges::copy(y.subspan(n + ns), direction.lambda.begin());
}

}
