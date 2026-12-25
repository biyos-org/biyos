#include "enumeration.hpp"

#include "bases.hpp"
#include "dense.hpp"
#include "simplex/form/form.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace biyos::test
{

namespace
{

using simplex::Bounds;
using simplex::Form;

constexpr Real kSingular = 1e-9;
constexpr Real kZero = 1e-9;

struct Choice
{
    std::vector<Index> basics;
    std::vector<Index> others;
};

Choice choice_of(std::uint32_t mask, std::size_t size)
{
    Choice choice;
    for (std::size_t j = 0; j < size; ++j)
    {
        const bool basic = (mask >> j & 1U) != 0;
        (basic ? choice.basics : choice.others).push_back(to_index(j));
    }
    return choice;
}

Dense basis_matrix(const Form &form, std::span<const Index> basics)
{
    Dense dense = zeros(form.m());
    for (std::size_t p = 0; p < basics.size(); ++p)
    {
        const std::vector<Real> column = dense_column(form.columns, basics[p]);
        for (Index i = 0; i < form.m(); ++i)
        {
            dense.at(i, to_index(p)) = column[to_size(i)];
        }
    }
    return dense;
}

bool singular(const Partial &partial)
{
    for (Index i = 0; i < partial.lu.size; ++i)
    {
        if (!(std::abs(partial.lu.at(i, i)) > kSingular))
        {
            return true;
        }
    }
    return false;
}

Real cost_of(const Form &form, Index variable)
{
    return variable < form.n() ? form.objective.costs[to_size(variable)] : 0.0;
}

Real product(std::span<const Real> left, std::span<const Real> right)
{
    Real sum = 0.0;
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        sum += left[i] * right[i];
    }
    return sum;
}

bool held_well(const Bounds &bounds, Index variable, Real d)
{
    const std::size_t j = to_size(variable);
    const bool down = d <= kZero || std::isfinite(bounds.lower[j]);
    return down && (d >= -kZero || std::isfinite(bounds.upper[j]));
}

bool dual_feasible(const Form &form, const Partial &partial, const Choice &choice)
{
    std::vector<Real> costs;
    for (const Index j : choice.basics)
    {
        costs.push_back(cost_of(form, j));
    }
    const std::vector<Real> y = solve_dense_transposed(partial, costs);
    const auto well = [&](Index j)
    {
        return held_well(form.bounds,
                         j,
                         cost_of(form, j) - product(dense_column(form.columns, j), y));
    };
    return std::ranges::all_of(choice.others, well);
}

Real rest_of(const Bounds &bounds, Index variable, bool upper)
{
    const Real below = bounds.lower[to_size(variable)];
    const Real above = bounds.upper[to_size(variable)];
    if (upper && std::isfinite(above))
    {
        return above;
    }
    if (std::isfinite(below))
    {
        return below;
    }
    return std::isfinite(above) ? above : 0.0;
}

std::vector<Real> completed(const Form &form,
                            const Partial &partial,
                            const Choice &choice,
                            std::uint32_t sides)
{
    std::vector<Real> x(form.bounds.lower.size(), 0.0);
    std::vector<Real> rhs(form.constants.size(), 0.0);
    std::ranges::transform(form.constants, rhs.begin(), [](Real value) { return -value; });
    for (std::size_t k = 0; k < choice.others.size(); ++k)
    {
        const Index j = choice.others[k];
        x[to_size(j)] = rest_of(form.bounds, j, (sides >> k & 1U) != 0);
        const std::vector<Real> column = dense_column(form.columns, j);
        for (std::size_t i = 0; i < rhs.size(); ++i)
        {
            rhs[i] -= column[i] * x[to_size(j)];
        }
    }
    const std::vector<Real> basics = solve_dense(partial, rhs);
    for (std::size_t p = 0; p < basics.size(); ++p)
    {
        x[to_size(choice.basics[p])] = basics[p];
    }
    return x;
}

bool inside(const Bounds &bounds, std::span<const Real> x)
{
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        if (!(x[j] >= bounds.lower[j] - kZero && x[j] <= bounds.upper[j] + kZero))
        {
            return false;
        }
    }
    return true;
}

void improve(const Form &form, const Choice &choice, Best &best)
{
    const Partial partial = partial_of(basis_matrix(form, choice.basics));
    if (singular(partial))
    {
        return;
    }
    best.dual = best.dual || dual_feasible(form, partial, choice);
    for (std::uint32_t sides = 0; sides < 1U << choice.others.size(); ++sides)
    {
        const std::vector<Real> x = completed(form, partial, choice, sides);
        if (!inside(form.bounds, x))
        {
            continue;
        }
        const std::span<const Real> values = std::span(x).first(to_size(form.n()));
        const Real value = form.objective.constant + product(form.objective.costs, values);
        best.value = best.primal ? (std::min)(best.value, value) : value;
        best.primal = true;
    }
}

}

Best best_of(const Program &program)
{
    const Form form = form_of(program);
    const std::size_t size = form.bounds.lower.size();
    Best best;
    for (std::uint32_t mask = 0; mask < 1U << size; ++mask)
    {
        const Choice choice = choice_of(mask, size);
        if (choice.basics.size() == form.constants.size())
        {
            improve(form, choice, best);
        }
    }
    return best;
}

}
