#include "expr/analysis/intervals/elementary.hpp"

#include "core/numbers.hpp"
#include "core/numeric/angle.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/rounding.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>

namespace biyos
{

namespace
{
constexpr Real kPiUp = 2.0 * kHalfPiUp;
constexpr Real kInverseE = 0x1.78b56362cef38p-2;
static_assert(std::numeric_limits<Real>::digits == 53);

constexpr Interval kReals = Interval::entire();
constexpr Interval kNonnegative{0.0, kInfinity};
constexpr Interval kAboveOne{1.0, kInfinity};
constexpr Interval kUnit{-1.0, 1.0};
constexpr Interval kQuarterTurn{-kHalfPiUp, kHalfPiUp};
constexpr Interval kHalfTurn{0.0, kPiUp};
constexpr Interval kWholeTurn{-kPiUp, kPiUp};

struct Monotone
{
    Real (*value)(Real);
    Interval domain;
    Interval image;
    std::optional<Real> root;
    int steps;
    bool poles;
    bool rising;
};

constexpr Monotone kExp{
    .value = [](Real x) { return std::exp(x); },
    .domain = kReals,
    .image = kNonnegative,
    .root = std::nullopt,
    .steps = kLibmSteps,
    .poles = false,
    .rising = true,
};

constexpr Monotone kLog{
    .value = [](Real x) { return std::log(x); },
    .domain = kNonnegative,
    .image = kReals,
    .root = 1.0,
    .steps = kLibmSteps,
    .poles = true,
    .rising = true,
};

constexpr Monotone kSqrt{
    .value = [](Real x) { return std::sqrt(x); },
    .domain = kNonnegative,
    .image = kNonnegative,
    .root = 0.0,
    .steps = kRoundedSteps,
    .poles = false,
    .rising = true,
};

constexpr Monotone kAsin{
    .value = [](Real x) { return std::asin(x); },
    .domain = kUnit,
    .image = kQuarterTurn,
    .root = 0.0,
    .steps = kLibmSteps,
    .poles = false,
    .rising = true,
};

constexpr Monotone kAcos{
    .value = [](Real x) { return std::acos(x); },
    .domain = kUnit,
    .image = kHalfTurn,
    .root = 1.0,
    .steps = kLibmSteps,
    .poles = false,
    .rising = false,
};

constexpr Monotone kAtan{
    .value = [](Real x) { return std::atan(x); },
    .domain = kReals,
    .image = kQuarterTurn,
    .root = 0.0,
    .steps = kLibmSteps,
    .poles = false,
    .rising = true,
};

constexpr Monotone kSinh{
    .value = [](Real x) { return std::sinh(x); },
    .domain = kReals,
    .image = kReals,
    .root = 0.0,
    .steps = kLibmSteps,
    .poles = false,
    .rising = true,
};

constexpr Monotone kCosh{
    .value = [](Real x) { return std::cosh(x); },
    .domain = kNonnegative,
    .image = kAboveOne,
    .root = std::nullopt,
    .steps = kLibmSteps,
    .poles = false,
    .rising = true,
};

constexpr Monotone kTanh{
    .value = [](Real x) { return std::tanh(x); },
    .domain = kReals,
    .image = kUnit,
    .root = 0.0,
    .steps = kLibmSteps,
    .poles = false,
    .rising = true,
};

constexpr Monotone kAsinh{
    .value = [](Real x) { return std::asinh(x); },
    .domain = kReals,
    .image = kReals,
    .root = 0.0,
    .steps = kLibmSteps,
    .poles = false,
    .rising = true,
};

constexpr Monotone kAcosh{
    .value = [](Real x) { return std::acosh(x); },
    .domain = kAboveOne,
    .image = kNonnegative,
    .root = 1.0,
    .steps = kLibmSteps,
    .poles = false,
    .rising = true,
};

constexpr Monotone kAtanh{
    .value = [](Real x) { return std::atanh(x); },
    .domain = kUnit,
    .image = kReals,
    .root = 0.0,
    .steps = kLibmSteps,
    .poles = true,
    .rising = true,
};

constexpr Monotone kErf{
    .value = [](Real x) { return std::erf(x); },
    .domain = kReals,
    .image = kUnit,
    .root = 0.0,
    .steps = kLibmSteps,
    .poles = false,
    .rising = true,
};

Interval restrict(const Monotone &f, Interval value) noexcept
{
    const Interval inside = meet(value, f.domain);
    if (inside.is_empty() || !f.poles)
    {
        return inside;
    }
    const bool open = inside.upper() > f.domain.lower() && inside.lower() < f.domain.upper();
    return open ? inside : Interval::empty();
}

Interval sign_of(const Monotone &f, Interval inside) noexcept
{
    if (!f.root.has_value())
    {
        return Interval::entire();
    }
    return f.rising ? signs(inside, *f.root) : signs(-inside, -*f.root);
}

Interval monotone(const Monotone &f, Interval value) noexcept
{
    const Interval inside = restrict(f, value);
    if (inside.is_empty())
    {
        return inside;
    }
    const Real least = f.value(f.rising ? inside.lower() : inside.upper());
    const Real most = f.value(f.rising ? inside.upper() : inside.lower());
    const Interval values(shifted(least, -f.steps), shifted(most, f.steps));
    return meet(meet(values, f.image), sign_of(f, inside));
}

bool meets_cut(Interval y, Interval x) noexcept
{
    return y.lower() < 0.0 && y.upper() >= 0.0 && x.lower() < 0.0;
}

Interval hull_of(Interval y, Interval x) noexcept
{
    const std::array values{
        angle(y.lower(), x.lower()),
        angle(y.lower(), x.upper()),
        angle(y.upper(), x.lower()),
        angle(y.upper(), x.upper()),
    };
    const auto [least, most] = std::ranges::minmax(values);
    return {widen_down(least), widen_up(most)};
}

Interval turn_of(Interval x) noexcept
{
    return x.lower() >= 0.0 ? kQuarterTurn : kWholeTurn;
}

Interval side_of(Interval y, Interval x) noexcept
{
    const bool above = y.lower() >= 0.0;
    const bool below = y.upper() < 0.0 || (y.upper() <= 0.0 && x.lower() >= 0.0);
    return {above ? 0.0 : -kInfinity, below ? 0.0 : kInfinity};
}

Real entropy_value(Real value) noexcept
{
    return value > 0.0 ? value * std::log(value) : 0.0;
}

Real least_entropy(Interval inside) noexcept
{
    if (inside.lower() > kInverseE)
    {
        return entropy_value(inside.lower());
    }
    if (inside.upper() < kInverseE)
    {
        return entropy_value(inside.upper());
    }
    return entropy_value(kInverseE);
}

}

Interval exp(Interval value) noexcept
{
    return monotone(kExp, value);
}

Interval log(Interval value) noexcept
{
    return monotone(kLog, value);
}

Interval sqrt(Interval value) noexcept
{
    return monotone(kSqrt, value);
}

Interval asin(Interval value) noexcept
{
    return monotone(kAsin, value);
}

Interval acos(Interval value) noexcept
{
    return monotone(kAcos, value);
}

Interval atan(Interval value) noexcept
{
    return monotone(kAtan, value);
}

Interval atan2(Interval y, Interval x) noexcept
{
    if (y.is_empty() || x.is_empty())
    {
        return Interval::empty();
    }
    if (meets_cut(y, x))
    {
        return kWholeTurn;
    }
    return meet(meet(hull_of(y, x), turn_of(x)), side_of(y, x));
}

Interval sinh(Interval value) noexcept
{
    return monotone(kSinh, value);
}

Interval cosh(Interval value) noexcept
{
    return monotone(kCosh, abs(value));
}

Interval tanh(Interval value) noexcept
{
    return monotone(kTanh, value);
}

Interval asinh(Interval value) noexcept
{
    return monotone(kAsinh, value);
}

Interval acosh(Interval value) noexcept
{
    return monotone(kAcosh, value);
}

Interval atanh(Interval value) noexcept
{
    return monotone(kAtanh, value);
}

Interval hypot(Interval left, Interval right) noexcept
{
    if (left.is_empty() || right.is_empty())
    {
        return Interval::empty();
    }
    const Interval x = abs(left);
    const Interval y = abs(right);
    const Real least = widen_down(std::hypot(x.lower(), y.lower()));
    const Real most = widen_up(std::hypot(x.upper(), y.upper()));
    return meet(Interval(least, most), kNonnegative);
}

Interval erf(Interval value) noexcept
{
    return monotone(kErf, value);
}

Interval entropy(Interval value) noexcept
{
    const Interval inside = meet(value, kNonnegative);
    if (inside.is_empty())
    {
        return inside;
    }
    const Real left = entropy_value(inside.lower());
    const Real right = entropy_value(inside.upper());
    const Interval values(widen_down(least_entropy(inside)), widen_up((std::max)(left, right)));
    return meet(values, signs(inside, 1.0));
}

}
