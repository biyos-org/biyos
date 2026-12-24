#include "expr/analysis/curvature/exponents.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "expr/analysis/curvature/bends.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"

#include <cmath>
#include <span>

namespace biyos
{

namespace
{

constexpr Bend kFlat{
    .domain = kReals,
    .curvature = everywhere(Curvature::Affine),
    .monotonicity = everywhere(Monotonicity::Constant),
};

constexpr Bend kLinear{
    .domain = kReals,
    .curvature = everywhere(Curvature::Affine),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

constexpr Bend kParabola{
    .domain = kReals,
    .at = kOrigin,
    .curvature = everywhere(Curvature::Convex),
    .monotonicity =
        split(Monotonicity::Nonincreasing, Monotonicity::Nondecreasing, Monotonicity::Unknown),
};

constexpr Bend kCubic{
    .domain = kReals,
    .at = kOrigin,
    .curvature = split(Curvature::Concave, Curvature::Convex, Curvature::Unknown),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

constexpr Bend kOddRoot{
    .domain = kReals,
    .at = kOrigin,
    .curvature = split(Curvature::Convex, Curvature::Concave, Curvature::Unknown),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

constexpr Bend kSuperlinear{
    .domain = kNonnegatives,
    .curvature = everywhere(Curvature::Convex),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

constexpr Bend kSublinear{
    .domain = kNonnegatives,
    .curvature = everywhere(Curvature::Concave),
    .monotonicity = everywhere(Monotonicity::Nondecreasing),
};

constexpr Bend kReciprocal{
    .domain = kPositives,
    .curvature = everywhere(Curvature::Convex),
    .monotonicity = everywhere(Monotonicity::Nonincreasing),
};

constexpr Bend kEvenReciprocal{
    .domain = kReals,
    .at = kOrigin,
    .pole = true,
    .curvature = split(Curvature::Convex, Curvature::Convex, Curvature::Unknown),
    .monotonicity =
        split(Monotonicity::Nondecreasing, Monotonicity::Nonincreasing, Monotonicity::Unknown),
};

constexpr Bend kOddReciprocal{
    .domain = kReals,
    .at = kOrigin,
    .pole = true,
    .curvature = split(Curvature::Concave, Curvature::Convex, Curvature::Unknown),
    .monotonicity =
        split(Monotonicity::Nonincreasing, Monotonicity::Nonincreasing, Monotonicity::Unknown),
};

bool is_whole(Real value) noexcept
{
    return is_zero(std::fmod(value, 1.0));
}

bool is_even(Real value) noexcept
{
    return is_zero(std::fmod(value, 2.0));
}

const Bend &whole_power(Real exponent) noexcept
{
    if (exponent > 0.0)
    {
        if (is_even(exponent))
        {
            return kParabola;
        }
        return exponent > 1.0 ? kCubic : kLinear;
    }
    return is_even(exponent) ? kEvenReciprocal : kOddReciprocal;
}

}

const Bend &power_shape(Real exponent) noexcept
{
    if (is_zero(exponent))
    {
        return kFlat;
    }
    if (is_whole(exponent))
    {
        return whole_power(exponent);
    }
    if (exponent < 0.0)
    {
        return kReciprocal;
    }
    return exponent > 1.0 ? kSuperlinear : kSublinear;
}

const Bend &sign_shape(Real exponent) noexcept
{
    if (exponent > 1.0)
    {
        return kCubic;
    }
    return exponent < 1.0 ? kOddRoot : kLinear;
}

Profile power_bend(Interval base, Real exponent) noexcept
{
    return bend(power_shape(exponent), base);
}

Profile sign_bend(Interval base, Real exponent) noexcept
{
    return bend(sign_shape(exponent), base);
}

Curvature power_curvature(Interval base, Interval exponent, std::span<Argument> arguments) noexcept
{
    if (is_point(exponent))
    {
        const Profile profile = power_bend(base, exponent.lower());
        arguments[0] = profile.argument;
        arguments[1] = {.monotonicity = Monotonicity::Constant};
        return profile.curvature;
    }
    if (!(base.lower() > 0.0))
    {
        arguments[0] = {};
        arguments[1] = {};
        return Curvature::Unknown;
    }
    arguments[0] = {.monotonicity = monotonicity_of(exponent)};
    arguments[1] = {.monotonicity = monotonicity_of(base.lower() >= 1.0, base.upper() <= 1.0)};
    if (!is_point(base))
    {
        return Curvature::Unknown;
    }
    return arguments[1].monotonicity == Monotonicity::Constant ? Curvature::Affine
                                                               : Curvature::Convex;
}

}
