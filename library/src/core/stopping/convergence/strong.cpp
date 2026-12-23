#include "core/stopping/convergence/strong.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <optional>
#include <span>

namespace biyos::stopping
{

namespace
{

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

Real shortfall(const std::optional<Duals> &duals) noexcept
{
    if (!duals)
    {
        return kInfinity;
    }
    if (std::isnan(duals->a) || std::isnan(duals->b))
    {
        return kNan;
    }
    return (std::max)({0.0, -duals->a, -duals->b});
}

Real magnitude(const std::optional<Real> &multiplier) noexcept
{
    return multiplier ? std::abs(*multiplier) : kInfinity;
}

Real miss(const Corners &corners) noexcept
{
    if (!corners.lower && !corners.upper && !corners.vanishing)
    {
        return 0.0;
    }
    const Real lower = shortfall(corners.lower);
    const Real upper = shortfall(corners.upper);
    const Real apart = magnitude(corners.vanishing);
    const bool unknown = std::isnan(lower) || std::isnan(upper) || std::isnan(apart);
    return unknown ? kNan : (std::min)({lower, upper, apart});
}

std::optional<Real> largest_miss(const std::optional<std::span<const Corners>> &records) noexcept
{
    if (!records)
    {
        return std::nullopt;
    }
    Real worst = 0.0;
    for (const Corners &corners : *records)
    {
        const Real value = miss(corners);
        if (std::isnan(value))
        {
            return value;
        }
        worst = (std::max)(worst, value);
    }
    return worst;
}

}

Strong::Strong(const Lookup &lookup) : tolerances_(lookup) {}

Check Strong::check(const Record &record) const
{
    return stationarity_at(largest_miss(record.corners), record.scales, tolerances_);
}

GapStrong::GapStrong(const Lookup &lookup) : tolerances_(lookup) {}

Check GapStrong::check(const Record &record) const
{
    return gap_stationarity_at(largest_miss(record.corners), record.scales, tolerances_);
}

}
