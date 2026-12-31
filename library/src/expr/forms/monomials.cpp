#include "expr/forms/monomials.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "expr/forms/factors.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"

namespace biyos
{

namespace
{

constexpr Offset kNoFactor = -1;

void multiply(Real constant, Monomial &monomial)
{
    monomial.fits = monomial.fits && product_fits(monomial.coefficient, constant);
    monomial.coefficient *= constant;
}

void add_factor(const Graph &graph, Offset factor, Monomial &monomial)
{
    if (graph.op(factor) != Operator::Variable)
    {
        monomial.compound = factor;
        ++monomial.n_compounds;
        return;
    }
    if (monomial.degree < kDegree)
    {
        monomial.variables[monomial.degree] = graph.variable(factor);
    }
    ++monomial.degree;
}

}

Monomial monomial_of(const Graph &graph, Offset product, Real factor)
{
    Monomial monomial{
        .coefficient = factor,
        .fits = true,
        .variables = {},
        .degree = 0,
        .compound = kNoFactor,
        .n_compounds = 0,
    };
    const auto scale = [&monomial](Real constant) { multiply(constant, monomial); };
    const auto take = [&](Offset child) { add_factor(graph, child, monomial); };
    visit_factors(graph, product, scale, take);
    return monomial;
}

}
