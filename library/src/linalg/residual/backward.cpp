#include "linalg/residual/backward.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>

namespace biyos::linalg
{

namespace
{

constexpr Real kCutoff = 1000.0;
constexpr Real kInfinity = std::numeric_limits<Real>::infinity();

Real quotient_of(Real residual, Real denominator) noexcept
{
    if (denominator > 0.0 && std::isfinite(denominator))
    {
        return std::abs(residual) / denominator;
    }
    return std::abs(residual) > 0.0 ? kInfinity : 0.0;
}

}

Real Backward::worst() const noexcept
{
    return (std::max)(omega1, omega2);
}

Backward backward_of(const Terms &terms) noexcept
{
    if (!std::isfinite(terms.x_norm) || !all_finite(terms.residual) || !all_finite(terms.magnitude))
    {
        return {.omega1 = kInfinity, .omega2 = kInfinity};
    }
    const Real n = static_cast<Real>(terms.residual.size());
    const Real cutoff = kCutoff * n * std::numeric_limits<Real>::epsilon();
    Backward backward{.omega1 = 0.0, .omega2 = 0.0};
    for (std::size_t i = 0; i < terms.residual.size(); ++i)
    {
        const Real b = std::abs(terms.b[i]);
        const Real denominator1 = terms.magnitude[i] + b;
        const Real spread = terms.norms[i] * terms.x_norm;
        if (denominator1 > cutoff * (spread + b))
        {
            backward.omega1 =
                (std::max)(backward.omega1, quotient_of(terms.residual[i], denominator1));
        }
        else
        {
            const Real denominator2 = terms.magnitude[i] + spread;
            backward.omega2 =
                (std::max)(backward.omega2, quotient_of(terms.residual[i], denominator2));
        }
    }
    return backward;
}

}
