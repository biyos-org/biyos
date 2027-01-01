#include "expr/evaluation/hessian/tangents.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "expr/evaluation/derivatives/partials.hpp"
#include "expr/graph/node.hpp"
#include "expr/tape/frame.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace biyos
{

namespace
{

Real operand(const Frame &frame, std::uint32_t slot) noexcept
{
    return frame.slots[slot];
}

Real cube(Real value) noexcept
{
    return value * value * value;
}

Bends quotient_of(const Frame &frame, std::span<const Real> partials) noexcept
{
    const Real square = partials[0] * partials[0];
    return {.xx = 0.0, .xy = -square, .yy = 2.0 * frame.result[0] * square};
}

Bends angle_of(std::span<const Real> partials) noexcept
{
    const Real along_y = partials[0];
    const Real along_x = partials[1];
    const Real cross = 2.0 * along_y * along_x;
    return {.xx = cross, .xy = along_x * along_x - along_y * along_y, .yy = -cross};
}

Real power_curve(Real exponent, Real base) noexcept
{
    if (!curved(exponent))
    {
        return 0.0;
    }
    return exponent * (exponent - 1.0) * std::pow(base, exponent - 2.0);
}

Real cross_curve(Real result, Real base, Real exponent) noexcept
{
    if (is_zero(result))
    {
        return 0.0;
    }
    return std::pow(base, exponent - 1.0) * (1.0 + exponent * std::log(base));
}

Real exponent_curve(Real result, Real base) noexcept
{
    if (is_zero(result))
    {
        return 0.0;
    }
    const Real log = std::log(base);
    return result * log * log;
}

Bends power_of(const Instruction &instruction, const Frame &frame) noexcept
{
    const Real base = operand(frame, instruction.first);
    const Real exponent = operand(frame, instruction.second);
    const Real x = unsigned_zero(base);
    return {.xx = power_curve(exponent, x),
            .xy = cross_curve(frame.result[0], x, exponent),
            .yy = exponent_curve(frame.result[0], base)};
}

Real sign_curve(Real exponent, Real value) noexcept
{
    if (!curved(exponent))
    {
        return 0.0;
    }
    return exponent * (exponent - 1.0) *
           std::copysign(std::pow(std::fabs(value), exponent - 2.0), value);
}

Bends bend(Real xx) noexcept
{
    return {.xx = xx, .xy = 0.0, .yy = 0.0};
}

}

bool curved(Real exponent) noexcept
{
    return !is_zero(exponent * (exponent - 1.0));
}

Bends bends_of(const Instruction &instruction,
               const Frame &frame,
               std::span<const Real> partials) noexcept
{
    const Real c = constant_of(instruction);
    switch (instruction.op)
    {
    case Operator::Constant:
    case Operator::Variable:
    case Operator::Sum:
    case Operator::Product:
    case Operator::Negation:
    case Operator::Abs:
    case Operator::Max:
    case Operator::Min:
    case Operator::PiecewiseLinear:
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
        return bend(0.0);
    case Operator::Division:
        return quotient_of(frame, partials);
    case Operator::Atan2:
        return angle_of(partials);
    case Operator::Power:
        return power_of(instruction, frame);
    case Operator::ConstantPower:
        return bend(power_curve(c, unsigned_zero(operand(frame, instruction.first))));
    case Operator::Exp:
    case Operator::Sinh:
    case Operator::Cosh:
        return bend(frame.result[0]);
    case Operator::Log:
        return bend(-partials[0] * partials[0]);
    case Operator::Sqrt:
        return bend(-2.0 * cube(partials[0]));
    case Operator::Sin:
    case Operator::Cos:
        return bend(-frame.result[0]);
    case Operator::Tan:
        return bend(2.0 * frame.result[0] * partials[0]);
    case Operator::Asin:
    case Operator::Acos:
        return bend(operand(frame, instruction.first) * cube(partials[0]));
    case Operator::Atan:
        return bend(-2.0 * operand(frame, instruction.first) * partials[0] * partials[0]);
    case Operator::Tanh:
        return bend(-2.0 * frame.result[0] * partials[0]);
    case Operator::Asinh:
    case Operator::Acosh:
        return bend(-operand(frame, instruction.first) * cube(partials[0]));
    case Operator::Atanh:
        return bend(2.0 * operand(frame, instruction.first) * partials[0] * partials[0]);
    case Operator::Entropy:
        return bend(1.0 / unsigned_zero(operand(frame, instruction.first)));
    case Operator::SignPower:
        return bend(sign_curve(c, unsigned_zero(operand(frame, instruction.first))));
    case Operator::Erf:
        return bend(-2.0 * operand(frame, instruction.first) * partials[0]);
    }
    return bend(0.0);
}

}
