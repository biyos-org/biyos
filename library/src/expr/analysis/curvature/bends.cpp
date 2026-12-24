#include "expr/analysis/curvature/bends.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"

#include <limits>

namespace biyos
{

namespace
{
constexpr Domain kUnit{.closure = {-1.0, 1.0}};
constexpr Domain kOpenUnit{.closure = {-1.0, 1.0}, .open_lower = true, .open_upper = true};
constexpr Domain kFromOne{.closure = {1.0, kInfinity}};
constexpr Interval kInverseE{0x1.78b56362cef37p-2, 0x1.78b56362cef38p-2};
static_assert(std::numeric_limits<Real>::digits == 53);

bool excludes(const Bend &shape, Real value) noexcept
{
    const Domain &domain = shape.domain;
    const bool lower = domain.open_lower && value <= domain.closure.lower();
    const bool upper = domain.open_upper && value >= domain.closure.upper();
    const bool pole = shape.pole && value >= shape.at.lower() && value <= shape.at.upper();
    return lower || upper || pole;
}

template <typename T> T side(const Split<T> &sides, const Arcs &arcs) noexcept
{
    if (arcs.size() > 1)
    {
        return sides.across;
    }
    return arcs.front() > 0 ? sides.above : sides.below;
}

}

const Bend kNegation{
    .domain = kReals,
    .curvature = everywhere(Curvature::Affine),
    .monotonicity = everywhere(Monotonicity::Nonincreasing),
};

const Bend kExp{
    .domain = kReals,
    .curvature = everywhere(Curvature::Convex),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

const Bend kLog{
    .domain = kPositives,
    .curvature = everywhere(Curvature::Concave),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

const Bend kSqrt{
    .domain = kNonnegatives,
    .curvature = everywhere(Curvature::Concave),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

const Bend kAbs{
    .domain = kReals,
    .at = kOrigin,
    .curvature = split(Curvature::Affine, Curvature::Affine, Curvature::Convex),
    .monotonicity =
        split(Monotonicity::Nonincreasing, Monotonicity::Nondecreasing, Monotonicity::Unknown),
};

const Bend kAsin{
    .domain = kUnit,
    .at = kOrigin,
    .curvature = split(Curvature::Concave, Curvature::Convex, Curvature::Unknown),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

const Bend kAcos{
    .domain = kUnit,
    .at = kOrigin,
    .curvature = split(Curvature::Convex, Curvature::Concave, Curvature::Unknown),
    .monotonicity = everywhere(Monotonicity::Nonincreasing),
};

const Bend kAtan{
    .domain = kReals,
    .at = kOrigin,
    .curvature = split(Curvature::Convex, Curvature::Concave, Curvature::Unknown),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

const Bend kSinh{
    .domain = kReals,
    .at = kOrigin,
    .curvature = split(Curvature::Concave, Curvature::Convex, Curvature::Unknown),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

const Bend kCosh{
    .domain = kReals,
    .at = kOrigin,
    .curvature = everywhere(Curvature::Convex),
    .monotonicity =
        split(Monotonicity::Nonincreasing, Monotonicity::Nondecreasing, Monotonicity::Unknown),
};

const Bend kTanh{
    .domain = kReals,
    .at = kOrigin,
    .curvature = split(Curvature::Convex, Curvature::Concave, Curvature::Unknown),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

const Bend kAsinh{
    .domain = kReals,
    .at = kOrigin,
    .curvature = split(Curvature::Convex, Curvature::Concave, Curvature::Unknown),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

const Bend kAcosh{
    .domain = kFromOne,
    .curvature = everywhere(Curvature::Concave),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

const Bend kAtanh{
    .domain = kOpenUnit,
    .at = kOrigin,
    .curvature = split(Curvature::Concave, Curvature::Convex, Curvature::Unknown),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

const Bend kEntropy{
    .domain = kNonnegatives,
    .at = kInverseE,
    .curvature = everywhere(Curvature::Convex),
    .monotonicity =
        split(Monotonicity::Nonincreasing, Monotonicity::Nondecreasing, Monotonicity::Unknown),
};

const Bend kErf{
    .domain = kReals,
    .at = kOrigin,
    .curvature = split(Curvature::Convex, Curvature::Concave, Curvature::Unknown),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

Arcs arcs_over(const Bend &shape, Interval box) noexcept
{
    const Interval inside = meet(box, shape.domain.closure);
    if (inside.is_empty() || (is_point(inside) && excludes(shape, inside.lower())))
    {
        return {};
    }
    if (shape.at.is_empty() || inside.upper() <= shape.at.lower())
    {
        return Arcs(0, 1);
    }
    return Arcs(inside.lower() >= shape.at.upper() ? 1 : 0, 2);
}

Profile bend(const Bend &shape, Interval child) noexcept
{
    const Arcs arcs = arcs_over(shape, child);
    if (arcs.empty())
    {
        return {};
    }
    const Interval inside = meet(child, shape.domain.closure);
    Argument argument{
        .monotonicity = side(shape.monotonicity, arcs),
        .cut_below = child.lower() < inside.lower() || excludes(shape, inside.lower()),
        .cut_above = child.upper() > inside.upper() || excludes(shape, inside.upper()),
    };
    if (is_point(inside))
    {
        argument.monotonicity = Monotonicity::Constant;
        return {.curvature = Curvature::Affine, .argument = argument};
    }
    return {.curvature = side(shape.curvature, arcs), .argument = argument};
}

}
