#include "expr/evaluation/derivatives/partials.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "expr/evaluation/derivatives/slopes.hpp"
#include "expr/graph/node.hpp"
#include "expr/graph/points.hpp"
#include "expr/tape/frame.hpp"
#include "expr/tape/tape.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>

namespace biyos
{

namespace
{

constexpr Real kThen = 1.0;
constexpr Real kOtherwise = 2.0;

std::span<Real> part(std::span<Real> partials, std::size_t k, const Frame &frame) noexcept
{
    return row(partials, k, frame.lanes);
}

template <Operator Op>
void slope(const Instruction &instruction, const Frame &frame, std::span<Real> partials) noexcept
{
    const std::span<const Real> x = row(frame, instruction.first);
    const Real constant = constant_of(instruction);
    for (std::size_t l = 0; l < frame.lanes; ++l)
    {
        partials[l] = slope_of(Op, constant, x[l], frame.result[l]);
    }
}

void product(const Instruction &instruction, const Frame &frame, std::span<Real> partials) noexcept
{
    const std::span<const std::uint32_t> factors = listed(instruction, frame.operands);
    const std::span<Real> running = frame.spare;
    std::ranges::fill(running, constant_of(instruction));
    for (std::size_t k = 0; k < factors.size(); ++k)
    {
        const std::span<const Real> x = row(frame, factors[k]);
        const std::span<Real> mine = part(partials, k, frame);
        for (std::size_t l = 0; l < frame.lanes; ++l)
        {
            mine[l] = running[l];
            running[l] *= x[l];
        }
    }
    std::ranges::fill(running, 1.0);
    for (std::size_t k = factors.size(); k > 0; --k)
    {
        const std::span<const Real> x = row(frame, factors[k - 1]);
        const std::span<Real> mine = part(partials, k - 1, frame);
        for (std::size_t l = 0; l < frame.lanes; ++l)
        {
            mine[l] *= running[l];
            running[l] *= x[l];
        }
    }
}

template <typename F>
void extreme(const Instruction &instruction,
             const Frame &frame,
             std::span<Real> partials,
             F better) noexcept
{
    const std::span<const std::uint32_t> operands = listed(instruction, frame.operands);
    const std::span<Real> best = frame.spare;
    std::ranges::copy(row(frame, operands[0]), best.begin());
    std::ranges::fill(partials, 0.0);
    for (std::size_t k = 1; k < operands.size(); ++k)
    {
        const std::span<const Real> x = row(frame, operands[k]);
        const auto index = static_cast<Real>(k);
        for (std::size_t l = 0; l < frame.lanes; ++l)
        {
            const bool wins = std::isnan(x[l]) || better(x[l], best[l]);
            partials[l] = wins ? index : partials[l];
            best[l] = wins ? x[l] : best[l];
        }
    }
}

void branch(const Instruction &instruction, const Frame &frame, std::span<Real> partials) noexcept
{
    const std::span<const Real> condition = row(frame, listed(instruction, frame.operands)[0]);
    for (std::size_t l = 0; l < frame.lanes; ++l)
    {
        partials[l] = is_zero(condition[l]) ? kOtherwise : kThen;
    }
}

void quotient(const Instruction &instruction, const Frame &frame, std::span<Real> partials) noexcept
{
    const std::span<const Real> divisor = row(frame, instruction.second);
    const std::span<Real> first = part(partials, 0, frame);
    const std::span<Real> second = part(partials, 1, frame);
    for (std::size_t l = 0; l < frame.lanes; ++l)
    {
        first[l] = 1.0 / divisor[l];
        second[l] = -frame.result[l] / divisor[l];
    }
}

void angle(const Instruction &instruction, const Frame &frame, std::span<Real> partials) noexcept
{
    const std::span<const Real> y = row(frame, instruction.first);
    const std::span<const Real> x = row(frame, instruction.second);
    const std::span<Real> first = part(partials, 0, frame);
    const std::span<Real> second = part(partials, 1, frame);
    for (std::size_t l = 0; l < frame.lanes; ++l)
    {
        const Real radius = std::hypot(x[l], y[l]);
        first[l] = x[l] / radius / radius;
        second[l] = -(y[l] / radius) / radius;
    }
}

Real exponent_slope(Real result, Real base) noexcept
{
    return is_zero(result) ? 0.0 : result * std::log(base);
}

void power(const Instruction &instruction, const Frame &frame, std::span<Real> partials) noexcept
{
    const std::span<const Real> base = row(frame, instruction.first);
    const std::span<const Real> exponent = row(frame, instruction.second);
    const std::span<Real> first = part(partials, 0, frame);
    const std::span<Real> second = part(partials, 1, frame);
    for (std::size_t l = 0; l < frame.lanes; ++l)
    {
        first[l] = power_slope(exponent[l], unsigned_zero(base[l]));
        second[l] = exponent_slope(frame.result[l], base[l]);
    }
}

void piecewise(const Instruction &instruction,
               const Frame &frame,
               std::span<Real> partials) noexcept
{
    const PiecewiseLinear pwl = piecewise_linear_of(instruction, frame.weights);
    const std::span<const Real> x = row(frame, instruction.first);
    for (std::size_t l = 0; l < frame.lanes; ++l)
    {
        partials[l] = slope_at(pwl, x[l]);
    }
}

void slopes_of(const Instruction &instruction,
               const Frame &frame,
               std::span<Real> partials) noexcept
{
    switch (instruction.op)
    {
    case Operator::Constant:
    case Operator::Variable:
        return;
    case Operator::Sum:
        std::ranges::fill(partials, 1.0);
        return;
    case Operator::Negation:
        std::ranges::fill(partials, -1.0);
        return;
    case Operator::Product:
        product(instruction, frame, partials);
        return;
    case Operator::Division:
        quotient(instruction, frame, partials);
        return;
    case Operator::ConstantPower:
        slope<Operator::ConstantPower>(instruction, frame, partials);
        return;
    case Operator::Power:
        power(instruction, frame, partials);
        return;
    case Operator::Exp:
        slope<Operator::Exp>(instruction, frame, partials);
        return;
    case Operator::Log:
        slope<Operator::Log>(instruction, frame, partials);
        return;
    case Operator::Sqrt:
        slope<Operator::Sqrt>(instruction, frame, partials);
        return;
    case Operator::Sin:
        slope<Operator::Sin>(instruction, frame, partials);
        return;
    case Operator::Cos:
        slope<Operator::Cos>(instruction, frame, partials);
        return;
    case Operator::Tan:
        slope<Operator::Tan>(instruction, frame, partials);
        return;
    case Operator::Abs:
        slope<Operator::Abs>(instruction, frame, partials);
        return;
    case Operator::Max:
        extreme(instruction, frame, partials, std::greater<>{});
        return;
    case Operator::Min:
        extreme(instruction, frame, partials, std::less<>{});
        return;
    case Operator::Asin:
        slope<Operator::Asin>(instruction, frame, partials);
        return;
    case Operator::Acos:
        slope<Operator::Acos>(instruction, frame, partials);
        return;
    case Operator::Atan:
        slope<Operator::Atan>(instruction, frame, partials);
        return;
    case Operator::Sinh:
        slope<Operator::Sinh>(instruction, frame, partials);
        return;
    case Operator::Cosh:
        slope<Operator::Cosh>(instruction, frame, partials);
        return;
    case Operator::Tanh:
        slope<Operator::Tanh>(instruction, frame, partials);
        return;
    case Operator::Asinh:
        slope<Operator::Asinh>(instruction, frame, partials);
        return;
    case Operator::Acosh:
        slope<Operator::Acosh>(instruction, frame, partials);
        return;
    case Operator::Atanh:
        slope<Operator::Atanh>(instruction, frame, partials);
        return;
    case Operator::Entropy:
        slope<Operator::Entropy>(instruction, frame, partials);
        return;
    case Operator::SignPower:
        slope<Operator::SignPower>(instruction, frame, partials);
        return;
    case Operator::Erf:
        slope<Operator::Erf>(instruction, frame, partials);
        return;
    case Operator::PiecewiseLinear:
        piecewise(instruction, frame, partials);
        return;
    case Operator::Atan2:
        angle(instruction, frame, partials);
        return;
    case Operator::LessEqual:
    case Operator::GreaterEqual:
    case Operator::Equal:
    case Operator::Less:
    case Operator::Greater:
    case Operator::NotEqual:
    case Operator::And:
    case Operator::Or:
    case Operator::Not:
        std::ranges::fill(partials, 0.0);
        return;
    case Operator::If:
        branch(instruction, frame, partials);
        return;
    }
}

}

void mark_undefined(const Frame &frame, std::span<Real> partials) noexcept
{
    constexpr Real kNan = (std::numeric_limits<Real>::quiet_NaN)();
    for (std::size_t k = 0; k < partials.size(); k += frame.lanes)
    {
        const std::span<Real> mine = partials.subspan(k, frame.lanes);
        for (std::size_t l = 0; l < frame.lanes; ++l)
        {
            mine[l] = std::isnan(frame.result[l]) ? kNan : mine[l];
        }
    }
}

std::uint32_t n_partials(const Instruction &instruction) noexcept
{
    switch (instruction.op)
    {
    case Operator::Constant:
    case Operator::Variable:
        return 0;
    case Operator::Product:
    case Operator::And:
    case Operator::Or:
        return instruction.second - instruction.first;
    case Operator::Division:
    case Operator::Power:
    case Operator::Atan2:
    case Operator::LessEqual:
    case Operator::GreaterEqual:
    case Operator::Equal:
    case Operator::Less:
    case Operator::Greater:
    case Operator::NotEqual:
        return 2;
    case Operator::Sum:
    case Operator::Negation:
    case Operator::ConstantPower:
    case Operator::Exp:
    case Operator::Log:
    case Operator::Sqrt:
    case Operator::Sin:
    case Operator::Cos:
    case Operator::Tan:
    case Operator::Abs:
    case Operator::Max:
    case Operator::Min:
    case Operator::Asin:
    case Operator::Acos:
    case Operator::Atan:
    case Operator::Sinh:
    case Operator::Cosh:
    case Operator::Tanh:
    case Operator::Asinh:
    case Operator::Acosh:
    case Operator::Atanh:
    case Operator::Entropy:
    case Operator::SignPower:
    case Operator::Erf:
    case Operator::PiecewiseLinear:
    case Operator::Not:
    case Operator::If:
        return 1;
    }
    return 0;
}

void partials_of(const Instruction &instruction,
                 const Frame &frame,
                 std::span<Real> partials) noexcept
{
    slopes_of(instruction, frame, partials);
    mark_undefined(frame, partials);
}

std::size_t chosen(Real partial) noexcept
{
    return static_cast<std::size_t>(partial);
}

}
