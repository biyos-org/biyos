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

}

void Judge::reserve(Index size)
{
    units_.assign(to_size(size), 1.0);
}

void Judge::aim(const Residual &residual,
                std::span<const Real> b,
                std::span<const Real> leeway,
                Real target) noexcept
{
    target_ = target;
    residual.scales(b, units_);
    for (std::size_t i = 0; i < units_.size(); ++i)
    {
        const Real least = (std::max)(Tolerances::half_digits(units_[i]), kSmallest);
        units_[i] = (std::max)(known(leeway[i]), least);
    }
}

Judge::Verdict Judge::verdict(const Backward &backward,
                              std::span<const Real> residual) const noexcept
{
    if (!std::isfinite(backward.worst()))
    {
        return {.backward = backward, .norm = kInfinity, .accepted = false};
    }
    Real norm = 0.0;
    bool within = true;
    for (std::size_t i = 0; i < units_.size(); ++i)
    {
        norm = std::hypot(norm, residual[i] / units_[i]);
        within = within && std::abs(residual[i]) <= units_[i];
    }
    return {
        .backward = backward,
        .norm = norm,
        .accepted = within || backward.worst() <= target_,
    };
}

std::span<const Real> Judge::units() const noexcept
{
    return units_;
}

}
