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

constexpr Real kEpsilon = std::numeric_limits<Real>::epsilon();
constexpr Real kInfinity = std::numeric_limits<Real>::infinity();

}

void Judge::reserve(Index size)
{
    scales_.assign(to_size(size), 1.0);
    allowed_.assign(to_size(size), 0.0);
    units_.assign(to_size(size), 1.0);
}

void Judge::aim(const Residual &residual,
                std::span<const Real> b,
                std::span<const Real> leeway,
                Real target) noexcept
{
    residual.scales(b, scales_);
    const Real level = (std::max)(target, kEpsilon);
    Real floor = 0.0;
    for (std::size_t i = 0; i < scales_.size(); ++i)
    {
        const Real allowed = leeway[i] + kEpsilon * std::abs(b[i]);
        const Real unit = allowed / level;
        const bool known = std::isfinite(unit);
        allowed_[i] = known ? allowed : 0.0;
        units_[i] = known ? (std::max)(scales_[i], unit) : scales_[i];
        floor = std::hypot(floor, allowed_[i] / units_[i]);
    }
    stop_ = (std::max)(target, floor);
}

Judge::Verdict Judge::verdict(const Backward &backward,
                              std::span<const Real> residual) const noexcept
{
    const bool finite = std::isfinite(backward.worst());
    Verdict result{.backward = backward, .norm = finite ? 0.0 : kInfinity, .settled = finite};
    for (std::size_t i = 0; i < scales_.size(); ++i)
    {
        result.norm = std::hypot(result.norm, residual[i] / units_[i]);
        result.settled = result.settled && settled(i, residual[i]);
    }
    return result;
}

bool Judge::accepts(const Verdict &verdict) const noexcept
{
    return verdict.norm <= stop_ || verdict.settled;
}

bool Judge::settled(std::size_t row, Real residual) const noexcept
{
    return Tolerances::settled(residual, scales_[row]) || std::abs(residual) <= allowed_[row];
}

Real Judge::stop() const noexcept
{
    return stop_;
}

std::span<const Real> Judge::units() const noexcept
{
    return units_;
}

}
