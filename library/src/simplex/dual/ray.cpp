#include "simplex/dual/ray.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "simplex/form/column.hpp"

#include <cstddef>

namespace biyos::simplex::dual
{

namespace
{

struct Term
{
    Real weight;
    Real bound;
    Real allowance;
    Real shift;
};

Term term_of(const Stage &stage, std::size_t j, Real weight) noexcept
{
    const Bounds &bounds = stage.bounds;
    const std::size_t n = bounds.lower.size() - stage.constants.size();
    const Real shift = j < n ? 0.0 : stage.constants[j - n];
    const bool above = weight > 0.0;
    return {.weight = weight,
            .bound = above ? bounds.upper[j] : bounds.lower[j],
            .allowance = above ? bounds.allowances.upper[j] : -bounds.allowances.lower[j],
            .shift = shift};
}

Real product(const Term &term) noexcept
{
    return is_zero(term.weight) ? 0.0 : term.weight * (term.bound + term.allowance - term.shift);
}

Term worst(const Stage &stage, std::size_t j, Noisy weight) noexcept
{
    const Term low = term_of(stage, j, weight.value - weight.noise);
    const Term high = term_of(stage, j, weight.value + weight.noise);
    return product(low) > product(high) ? low : high;
}

}

bool proves(const Stage &stage, std::span<const Noisy> weights) noexcept
{
    Sum sum;
    for (std::size_t j = 0; j < weights.size(); ++j)
    {
        const Term term = worst(stage, j, weights[j]);
        sum.add_product(-term.weight, term.bound);
        sum.add_product(-term.weight, term.allowance);
        sum.add_product(term.weight, term.shift);
    }
    const Noisy proved = sum.audited();
    return proved.value > proved.noise;
}

}
