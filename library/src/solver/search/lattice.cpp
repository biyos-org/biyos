#include "solver/search/lattice.hpp"

#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/zero.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "model/model.hpp"
#include "model/utils/linear.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace biyos::solver::search
{

namespace
{

constexpr Real kFarthest = 0x1p50;

Real divisor(Real first, Real second) noexcept
{
    while (!is_zero(second))
    {
        first = std::exchange(second, std::fmod(first, second));
    }
    return first;
}

bool integer_valued(VariableKind kind) noexcept
{
    switch (kind)
    {
    case VariableKind::Binary:
    case VariableKind::Integer:
    case VariableKind::SemiInteger:
        return true;
    case VariableKind::Continuous:
    case VariableKind::SemiContinuous:
        return false;
    }
    return false;
}

bool fixed(const Variable &column) noexcept
{
    return column.kind == VariableKind::Continuous && pinned(column.lower, column.upper);
}

std::optional<Lattice> divided(const Lattice &lattice, Real coefficient) noexcept
{
    if (!is_zero(std::fmod(coefficient, 1.0)))
    {
        return std::nullopt;
    }
    return Lattice{.constant = lattice.constant,
                   .step = divisor(std::fabs(coefficient), lattice.step)};
}

std::optional<Lattice> moved(const Lattice &lattice, Real coefficient, Real value) noexcept
{
    const Real product = coefficient * value;
    if (!exact_product(coefficient, value) || !exact_sum(lattice.constant, product))
    {
        return std::nullopt;
    }
    return Lattice{.constant = lattice.constant + product, .step = lattice.step};
}

std::optional<Lattice> joined(const Lattice &lattice,
                              Real coefficient,
                              const Variable &column) noexcept
{
    if (is_zero(coefficient))
    {
        return lattice;
    }
    if (integer_valued(column.kind))
    {
        return divided(lattice, coefficient);
    }
    if (fixed(column))
    {
        return moved(lattice, coefficient, column.lower);
    }
    return std::nullopt;
}

ExactSum excess(const Lattice &lattice, Real steps, Real value)
{
    ExactSum sum;
    sum.add(lattice.constant);
    sum.add_product(steps, lattice.step);
    sum.add(-value);
    return sum;
}

}

Real Lattice::raised(Real bound) const
{
    if (is_zero(step))
    {
        return (std::max)(bound, constant);
    }
    const Real quotient = (bound - constant) / step;
    if (!(std::fabs(quotient) < kFarthest))
    {
        return bound;
    }
    const Real nearest = std::round(quotient);
    const ExactSum reached = excess(*this, nearest, bound);
    const Real steps = reached.sign() < 0 ? nearest + 1.0 : nearest;
    const Real value = std::fma(steps, step, constant);
    const ExactSum left = excess(*this, steps, value);
    if (!reached.known() || !left.known())
    {
        return bound;
    }
    return left.sign() < 0 ? round_down(value) : value;
}

std::optional<Lattice> lattice_of(const Model &model,
                                  std::optional<Index> objective,
                                  Real sense,
                                  Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "lattice");
    std::optional<Lattice> lattice = Lattice{.constant = 0.0, .step = 0.0};
    if (!objective)
    {
        return lattice;
    }
    const Index function = *objective;
    if (!affine_functions(model)[to_size(function)])
    {
        return std::nullopt;
    }
    lattice->constant = sense * model.constants(function, function + 1).front();
    for (const LinearTerm &term : model.linear_terms(function, function + 1))
    {
        lattice = joined(*lattice, sense * term.coefficient, model.variable(term.variable));
        if (!lattice)
        {
            return std::nullopt;
        }
    }
    return lattice;
}

}
