#include "expr/forms/monomials.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "expr/forms/factors.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "expr/graph/uses.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace biyos
{

namespace
{

void multiply(Real constant, Monomial &monomial)
{
    monomial.fits = monomial.fits && product_fits(monomial.coefficient, constant);
    monomial.coefficient *= constant;
}

void add_variable(Index variable, Monomial &monomial)
{
    if (monomial.degree < kDegree)
    {
        monomial.variables[monomial.degree] = variable;
    }
    ++monomial.degree;
}

void add_factor(const Graph &graph, Offset factor, Monomial &monomial)
{
    if (graph.op(factor) == Operator::Variable)
    {
        add_variable(graph.variable(factor), monomial);
        return;
    }
    monomial.compounds.push_back(factor);
}

void add_factors(const Monomial &part, Monomial &monomial)
{
    multiply(part.coefficient, monomial);
    for (std::size_t k = 0; k < part.degree; ++k)
    {
        add_variable(part.variables[k], monomial);
    }
}

}

Monomial monomial_of(const Graph &graph, Offset product, Real factor)
{
    Monomial monomial{
        .coefficient = factor,
        .fits = true,
        .variables = {},
        .degree = 0,
        .compounds = {},
    };
    const auto scale = [&monomial](Real constant) { multiply(constant, monomial); };
    const auto take = [&](Offset child) { add_factor(graph, child, monomial); };
    visit_factors(graph, product, scale, take);
    return monomial;
}

Monomials::Monomials(const Graph &graph, const Uses &uses) : graph_(graph), uses_(uses) {}

const std::optional<Monomial> &Monomials::expand(Offset product)
{
    settle(product);
    return known_.at(product);
}

bool Monomials::opens(Offset factor) const noexcept
{
    const Operator op = graph_.op(factor);
    return op == Operator::Product || (op == Operator::Negation && !uses_.shared(factor));
}

bool Monomials::expands(const Monomial &monomial) const noexcept
{
    const auto open = [this](Offset factor) { return opens(factor); };
    return monomial.degree <= kDegree && std::ranges::all_of(monomial.compounds, open);
}

void Monomials::settle(Offset factor)
{
    stack_.push_back(factor);
    while (!stack_.empty())
    {
        const Offset node = stack_.back();
        if (known_.contains(node) || resolve(node))
        {
            stack_.pop_back();
        }
    }
}

bool Monomials::resolve(Offset factor)
{
    Monomial monomial = monomial_of(graph_, factor, 1.0);
    if (!monomial.fits || !expands(monomial))
    {
        known_.emplace(factor, std::nullopt);
        return true;
    }
    const std::size_t size = stack_.size();
    const auto unknown = [this](Offset compound) { return !known_.contains(compound); };
    std::ranges::copy_if(monomial.compounds, std::back_inserter(stack_), unknown);
    if (stack_.size() > size)
    {
        return false;
    }
    std::optional<Monomial> full = combined(std::move(monomial));
    known_.emplace(factor, full && full->fits ? std::move(full) : std::nullopt);
    return true;
}

std::optional<Monomial> Monomials::combined(Monomial monomial) const
{
    const std::vector<Offset> compounds = std::exchange(monomial.compounds, {});
    for (const Offset factor : compounds)
    {
        const std::optional<Monomial> &part = known_.at(factor);
        if (!part)
        {
            return std::nullopt;
        }
        add_factors(*part, monomial);
    }
    if (monomial.degree > kDegree)
    {
        return std::nullopt;
    }
    return monomial;
}

}
