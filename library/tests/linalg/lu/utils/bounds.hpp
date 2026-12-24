#pragma once

#include "basis.hpp"
#include "core/numbers.hpp"
#include "dense.hpp"
#include "linalg/lu/factors.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

struct Product
{
    Dense value;
    Dense magnitude;
};

struct Solved
{
    std::span<const Real> rhs;
    std::span<const Real> solution;
};

struct Growth
{
    std::vector<Real> values;
    Index roundings;
};

struct Agreement
{
    Index violations;
    Real condition;
};

Real gamma(Index k);
Product product_of(const linalg::lu::Factors &factors, Index size);
Index factor_violations(const Basis &basis,
                        const linalg::lu::Factors &factors,
                        const linalg::Deficiency &deficiency,
                        Real small);
Index multiplier_violations(const linalg::lu::Factors &factors, Real u);
Index residual_violations(const Basis &basis,
                          const linalg::lu::Factors &factors,
                          const linalg::Deficiency &deficiency,
                          Solved solved);
Index transposed_violations(const Basis &basis,
                            const linalg::lu::Factors &factors,
                            const linalg::Deficiency &deficiency,
                            Solved solved);
Index residual_violations(const Basis &basis, Solved solved, const Growth &growth);
Index transposed_violations(const Basis &basis, Solved solved, const Growth &growth);
Agreement agreement_of(const Basis &basis, Solved solved, const Growth &growth);
Agreement transposed_agreement_of(const Basis &basis, Solved solved, const Growth &growth);

}
