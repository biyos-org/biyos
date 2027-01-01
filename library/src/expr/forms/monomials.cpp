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

bool is_quadratic(const Monomial &monomial) noexcept
{
    return monomial.fits && monomial.degree <= kDegree;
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

std::optional<Monomial> Monomials::expand(Offset product)
{
    Monomial monomial = monomial_of(graph_, product, 1.0);
    if (push_unknown(monomial))
    {
        settle();
    }
    return combined(std::move(monomial));
}

bool Monomials::opens(Offset factor) const noexcept
{
    const bool closed = graph_.op(factor) == Operator::Negation && uses_.shared(factor);
    return is_product(graph_, factor) && !closed;
}

bool Monomials::expands(const Monomial &monomial) const noexcept
{
    const auto open = [this](Offset factor) { return opens(factor); };
    return is_quadratic(monomial) && std::ranges::all_of(monomial.compounds, open);
}

bool Monomials::push_unknown(const Monomial &monomial)
{
    if (!expands(monomial))
    {
        return false;
    }
    const std::size_t size = stack_.size();
    const auto unknown = [this](Offset factor) { return !known_.contains(factor); };
    std::ranges::copy_if(monomial.compounds, std::back_inserter(stack_), unknown);
    return stack_.size() > size;
}

void Monomials::settle()
{
    while (!stack_.empty())
    {
        const Offset factor = stack_.back();
        if (known_.contains(factor) || resolve(factor))
        {
            stack_.pop_back();
        }
    }
}

bool Monomials::resolve(Offset factor)
{
    Monomial monomial = monomial_of(graph_, factor, 1.0);
    if (push_unknown(monomial))
    {
        return false;
    }
    known_.emplace(factor, combined(std::move(monomial)));
    return true;
}

std::optional<Monomial> Monomials::combined(Monomial monomial) const
{
    if (!expands(monomial))
    {
        return std::nullopt;
    }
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
    if (!is_quadratic(monomial))
    {
        return std::nullopt;
    }
    return monomial;
}

}
