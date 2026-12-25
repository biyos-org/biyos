#include "expr/analysis/curvature/outline.hpp"

#include "core/numbers.hpp"
#include "expr/analysis/curvature/bends.hpp"
#include "expr/analysis/curvature/exponents.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/curvature/waves.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/node.hpp"

#include <cstdint>
#include <optional>

namespace biyos
{

namespace
{

constexpr Bend kUnknown{
    .domain = kReals,
    .curvature = everywhere(Curvature::Unknown),
    .monotonicity = everywhere(Monotonicity::Unknown),
};

}

Domain Outline::domain() const noexcept
{
    return wave_ != nullptr ? kReals : bend_->domain;
}

bool Outline::defined(Interval box) const noexcept
{
    return wave_ != nullptr ? defined_over(*wave_, box) : defined_over(*bend_, box);
}

std::optional<Interval> Outline::period() const noexcept
{
    if (wave_ == nullptr)
    {
        return std::nullopt;
    }
    return wave_->period;
}

Arcs Outline::arcs(Interval box) const noexcept
{
    return wave_ != nullptr ? quarters_over(box) : arcs_over(*bend_, box);
}

Arc Outline::arc(std::int64_t position) const noexcept
{
    return wave_ != nullptr ? arc_at(*wave_, position) : arc_at(*bend_, position);
}

Profile Outline::profile(Interval box) const noexcept
{
    return wave_ != nullptr ? wave(*wave_, box) : bend(*bend_, box);
}

Outline outline_of(Operator op, Real constant) noexcept
{
    switch (op)
    {
    case Operator::Negation:
        return Outline(kNegation);
    case Operator::ConstantPower:
        return Outline(power_shape(constant));
    case Operator::Exp:
        return Outline(kExp);
    case Operator::Log:
        return Outline(kLog);
    case Operator::Sqrt:
        return Outline(kSqrt);
    case Operator::Sin:
        return Outline(kSine);
    case Operator::Cos:
        return Outline(kCosine);
    case Operator::Tan:
        return Outline(kTangent);
    case Operator::Abs:
        return Outline(kAbs);
    case Operator::Asin:
        return Outline(kAsin);
    case Operator::Acos:
        return Outline(kAcos);
    case Operator::Atan:
        return Outline(kAtan);
    case Operator::Sinh:
        return Outline(kSinh);
    case Operator::Cosh:
        return Outline(kCosh);
    case Operator::Tanh:
        return Outline(kTanh);
    case Operator::Asinh:
        return Outline(kAsinh);
    case Operator::Acosh:
        return Outline(kAcosh);
    case Operator::Atanh:
        return Outline(kAtanh);
    case Operator::Entropy:
        return Outline(kEntropy);
    case Operator::SignPower:
        return Outline(sign_shape(constant));
    case Operator::Erf:
        return Outline(kErf);
    case Operator::Constant:
    case Operator::Variable:
    case Operator::Sum:
    case Operator::Product:
    case Operator::Division:
    case Operator::Power:
    case Operator::Max:
    case Operator::Min:
    case Operator::PiecewiseLinear:
    case Operator::Atan2:
    case Operator::LessEqual:
    case Operator::GreaterEqual:
    case Operator::Equal:
    case Operator::Less:
    case Operator::Greater:
    case Operator::NotEqual:
    case Operator::And:
    case Operator::Or:
    case Operator::Not:
    case Operator::If:
        break;
    }
    return Outline(kUnknown);
}

}
