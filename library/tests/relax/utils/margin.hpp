#pragma once

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "exact.hpp"
#include "relax/envelopes/row.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <type_traits>
#include <vector>

namespace biyos::test
{

template <std::size_t N>
using Values =
    std::conditional_t<N == std::dynamic_extent, std::span<const Real>, std::array<Real, N>>;

template <std::size_t Factors> relax::Row<Factors> scaled(relax::Row<Factors> row, Real scale)
{
    row.lower *= scale;
    row.upper *= scale;
    return row;
}

template <std::size_t Factors> bool is_free(const relax::Row<Factors> &row)
{
    return !bounded(row.lower) && !bounded(row.upper);
}

template <std::size_t Factors>
Exact margin_of(const relax::Row<Factors> &row,
                Term value,
                const Values<Factors> &factors,
                Term allowance = {})
{
    const bool below = bounded(row.lower);
    const Real sense = below ? 1.0 : -1.0;
    std::vector<Term> sum{{sense * value.left, value.right},
                          {-sense, below ? row.lower : row.upper},
                          {-allowance.left, allowance.right}};
    for (std::size_t k = 0; k < row.coefficients.size(); ++k)
    {
        sum.push_back({sense * row.coefficients[k], factors[k]});
    }
    return exact_sum(sum);
}

template <std::size_t Factors>
int margin_sign(const relax::Row<Factors> &row,
                Term value,
                const Values<Factors> &factors,
                Term allowance = {})
{
    return margin_of(row, value, factors, allowance).sign();
}

template <std::size_t Factors>
bool admits(const relax::Row<Factors> &row, Term value, const Values<Factors> &factors)
{
    const relax::Row<Factors> floor{.coefficients = row.coefficients, .lower = row.lower};
    const relax::Row<Factors> ceiling{.coefficients = row.coefficients, .upper = row.upper};
    return (is_free(floor) || margin_sign(floor, value, factors) >= 0) &&
           (is_free(ceiling) || margin_sign(ceiling, value, factors) >= 0);
}

}
