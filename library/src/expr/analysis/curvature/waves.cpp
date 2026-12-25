#include "expr/analysis/curvature/waves.hpp"

#include "core/numbers.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <ranges>

namespace biyos
{

namespace
{

constexpr Real kFar = 0x1p52;
static_assert(std::numeric_limits<Real>::digits == 53);
constexpr std::size_t kWidest = 2;
constexpr std::int64_t kTurn = 4;
constexpr Interval kQuarter{kHalfPiDown, kHalfPiUp};
constexpr Interval kHalfTurn{2.0 * kHalfPiDown, 2.0 * kHalfPiUp};
constexpr Interval kFullTurn{4.0 * kHalfPiDown, 4.0 * kHalfPiUp};

Real upper_factor(Real quarter) noexcept
{
    return quarter < 0.0 ? kHalfPiDown : kHalfPiUp;
}

Real lower_factor(Real quarter) noexcept
{
    return quarter < 0.0 ? kHalfPiUp : kHalfPiDown;
}

std::optional<std::int64_t> quarter_below(Real value) noexcept
{
    if (!(std::fabs(value) <= kFar))
    {
        return std::nullopt;
    }
    const Real guess = std::floor(value / kHalfPiDown);
    for (const Real quarter : {guess, guess - 1.0})
    {
        if (std::fma(quarter, upper_factor(quarter), -value) <= 0.0)
        {
            return static_cast<std::int64_t>(quarter);
        }
    }
    return std::nullopt;
}

std::optional<std::int64_t> quarter_above(Real value) noexcept
{
    if (!(std::fabs(value) <= kFar))
    {
        return std::nullopt;
    }
    const Real guess = std::ceil(value / kHalfPiDown);
    for (const Real quarter : {guess, guess + 1.0})
    {
        if (std::fma(quarter, lower_factor(quarter), -value) >= 0.0)
        {
            return static_cast<std::int64_t>(quarter);
        }
    }
    return std::nullopt;
}

std::size_t phase(std::int64_t quarter) noexcept
{
    return static_cast<std::size_t>(((quarter % kTurn) + kTurn) % kTurn);
}

bool is_pole(std::int64_t boundary) noexcept
{
    return boundary % 2 != 0;
}

bool crosses_pole(const Arcs &quarters) noexcept
{
    return std::ranges::any_of(quarters | std::views::drop(1), is_pole);
}

}

const Wave kSine{
    .curvatures = {Curvature::Concave, Curvature::Concave, Curvature::Convex, Curvature::Convex},
    .monotonicities =
        {
            Monotonicity::Nondecreasing,
            Monotonicity::Nonincreasing,
            Monotonicity::Nonincreasing,
            Monotonicity::Nondecreasing,
        },
    .period = kFullTurn,
    .poles = false,
};

const Wave kCosine{
    .curvatures = {Curvature::Concave, Curvature::Convex, Curvature::Convex, Curvature::Concave},
    .monotonicities =
        {
            Monotonicity::Nonincreasing,
            Monotonicity::Nonincreasing,
            Monotonicity::Nondecreasing,
            Monotonicity::Nondecreasing,
        },
    .period = kFullTurn,
    .poles = false,
};

const Wave kTangent{
    .curvatures = {Curvature::Convex, Curvature::Concave, Curvature::Convex, Curvature::Concave},
    .monotonicities =
        {
            Monotonicity::Nondecreasing,
            Monotonicity::Nondecreasing,
            Monotonicity::Nondecreasing,
            Monotonicity::Nondecreasing,
        },
    .period = kHalfTurn,
    .poles = true,
};

bool defined_over(const Wave &shape, Interval box) noexcept
{
    if (!shape.poles || is_point(box))
    {
        return !box.is_empty();
    }
    const Arcs quarters = quarters_over(box);
    return !quarters.empty() && !crosses_pole(quarters);
}

Arcs quarters_over(Interval box) noexcept
{
    const std::optional<std::int64_t> first = quarter_below(box.lower());
    const std::optional<std::int64_t> last = quarter_above(box.upper());
    if (!first.has_value() || !last.has_value())
    {
        return {};
    }
    return Arcs(*first, (std::max)(*last, *first + 1));
}

Arc arc_at(const Wave &shape, std::int64_t quarter) noexcept
{
    const Real start = static_cast<Real>(quarter);
    const Interval first = Interval::point(start) * kQuarter;
    const Interval last = Interval::point(start + 1.0) * kQuarter;
    const bool pole = is_pole(quarter);
    return {
        .inner = {first.upper(), last.lower()},
        .outer = {first.lower(), last.upper()},
        .curvature = shape.curvatures[phase(quarter)],
        .monotonicity = shape.monotonicities[phase(quarter)],
        .open_lower = shape.poles && pole,
        .open_upper = shape.poles && !pole,
    };
}

Profile wave(const Wave &shape, Interval child) noexcept
{
    if (is_point(child))
    {
        return {.curvature = Curvature::Affine,
                .argument = {.monotonicity = Monotonicity::Constant}};
    }
    const Arcs quarters = quarters_over(child);
    if (quarters.empty() || quarters.size() > kWidest || (shape.poles && crosses_pole(quarters)))
    {
        return {};
    }
    Curvature curvature = Curvature::Affine;
    Monotonicity monotonicity = Monotonicity::Constant;
    for (const std::int64_t quarter : quarters)
    {
        curvature = common(curvature, shape.curvatures[phase(quarter)]);
        monotonicity = common(monotonicity, shape.monotonicities[phase(quarter)]);
    }
    return {.curvature = curvature, .argument = {.monotonicity = monotonicity}};
}

}
