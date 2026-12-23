#pragma once

#include "basis.hpp"
#include "core/numbers.hpp"
#include "dense.hpp"
#include "linalg/lu/factors.hpp"

#include <span>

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
Agreement agreement_of(const Basis &basis, Solved solved);
Agreement transposed_agreement_of(const Basis &basis, Solved solved);

}
