#include "linalg/residual/judge.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/residual.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>

namespace biyos::linalg
{

namespace
{

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kSmallest = (std::numeric_limits<Real>::min)();

Real known(Real leeway) noexcept
{
    return std::isfinite(leeway) ? leeway : 0.0;
}

bool positive(Real share) noexcept
{
    return share > 0.0;
}

Real spent(Real residual, Real floor, Real share) noexcept
{
    const Real excess = std::abs(residual) - floor;
    if (excess <= 0.0)
    {
        return 0.0;
    }
    return positive(share) ? excess / share : kInfinity;
}

}

void Judge::reserve(Index size)
{
    floor_.assign(to_size(size), 0.0);
    share_.assign(to_size(size), 0.0);
    units_.assign(to_size(size), 1.0);
}

void Judge::aim(const Residual &residual,
                std::span<const Real> b,
                const Leeway &leeway,
                Real target) noexcept
{
    residual.scales(b, units_);
    std::ranges::transform(leeway.share, share_.begin(), known);
    const Real spread = std::sqrt(static_cast<Real>(std::ranges::count_if(share_, positive)));
    for (std::size_t i = 0; i < units_.size(); ++i)
    {
        const Real held = (std::max)(Tolerances::half_digits(units_[i]), known(target * units_[i]));
        floor_[i] = (std::max)({known(leeway.floor[i]), held, kSmallest});
        units_[i] = positive(share_[i]) ? floor_[i] + share_[i] / spread : floor_[i];
    }
}

bool Judge::accepts(std::span<const Real> residual) const noexcept
{
    Real total = 0.0;
    for (std::size_t i = 0; i < residual.size(); ++i)
    {
        total += spent(residual[i], floor_[i], share_[i]);
    }
    return total <= 1.0;
}

Judge::Verdict Judge::verdict(const Backward &backward,
                              std::span<const Real> residual) const noexcept
{
    if (!std::isfinite(backward.worst()))
    {
        return {.backward = backward, .norm = kInfinity, .accepted = false};
    }
    Real norm = 0.0;
    for (std::size_t i = 0; i < units_.size(); ++i)
    {
        norm = std::hypot(norm, residual[i] / units_[i]);
    }
    return {
        .backward = backward,
        .norm = norm,
        .accepted = accepts(residual),
    };
}

std::span<const Real> Judge::units() const noexcept
{
    return units_;
}

}
