#include "backward.hpp"

#include "core/numeric/larger.hpp"
#include "dense.hpp"
#include "linalg/vector/norm.hpp"

#include <cmath>
#include <span>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::infinity_norm;
using linalg::Lu;
using linalg::one_norm;

class Doubled
{
  public:
    explicit Doubled(Real value) : value_(value) {}

    void subtract(Real a, Real b)
    {
        const Real product = a * b;
        const Real difference = value_ - product;
        const Real seen = difference - value_;
        error_ += (value_ - (difference - seen)) - (product + seen);
        error_ -= std::fma(a, b, -product);
        value_ = difference;
    }

    Real value() const { return value_ + error_; }

  private:
    Real value_;
    Real error_ = 0.0;
};

struct System
{
    Dense matrix;
    std::vector<Real> norms;
    bool transposed;

    Real at(Index i, Index k) const { return transposed ? matrix.at(k, i) : matrix.at(i, k); }
};

System system_of(const Basis &basis, bool transposed)
{
    System system{.matrix = dense_of(basis), .norms = {}, .transposed = transposed};
    const std::size_t size = to_size(system.matrix.size);
    const std::span<const Real> entries = system.matrix.entries;
    for (std::size_t j = 0; j < size; ++j)
    {
        system.norms.push_back(infinity_norm(entries.subspan(j * size, size)));
    }
    return system;
}

std::vector<Real> solved(Lu &lu, const System &system, std::vector<Real> x)
{
    if (system.transposed)
    {
        lu.solve_transposed(x);
    }
    else
    {
        lu.solve(x);
    }
    return x;
}

std::vector<Real> doubled_residual(const System &system,
                                   std::span<const Real> rhs,
                                   std::span<const Real> x)
{
    std::vector<Real> residual;
    for (Index i = 0; i < system.matrix.size; ++i)
    {
        Doubled sum(rhs[to_size(i)]);
        for (Index k = 0; k < system.matrix.size; ++k)
        {
            sum.subtract(system.at(i, k), x[to_size(k)]);
        }
        residual.push_back(sum.value());
    }
    return residual;
}

Real backward_error(const System &system, std::span<const Real> rhs, std::span<const Real> x)
{
    const std::vector<Real> residual = doubled_residual(system, rhs, x);
    Real weighted = 0.0;
    for (std::size_t k = 0; k < x.size(); ++k)
    {
        weighted += system.norms[k] * std::abs(x[k]);
    }
    const Real sum = one_norm(x);
    Real worst = 0.0;
    for (std::size_t i = 0; i < residual.size(); ++i)
    {
        const Real scale = system.transposed ? system.norms[i] * sum : weighted;
        worst = larger(worst, std::abs(residual[i]) / scale);
    }
    return worst;
}

std::vector<Real> refined(Lu &lu,
                          const System &system,
                          std::span<const Real> rhs,
                          std::vector<Real> x)
{
    std::vector<Real> residual =
        system.transposed ? times_transposed(system.matrix, x) : times(system.matrix, x);
    for (std::size_t i = 0; i < residual.size(); ++i)
    {
        residual[i] = rhs[i] - residual[i];
    }
    const std::vector<Real> step = solved(lu, system, std::move(residual));
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        x[i] += step[i];
    }
    return x;
}

}

Accuracy accuracy_of(Lu &lu, const Basis &basis)
{
    Accuracy worst;
    for (const bool transposed : {false, true})
    {
        const System system = system_of(basis, transposed);
        std::vector<Real> unit(system.norms.size(), 0.0);
        for (Real &entry : unit)
        {
            entry = 1.0;
            const std::vector<Real> x = solved(lu, system, unit);
            worst.solved = larger(worst.solved, backward_error(system, unit, x));
            const std::vector<Real> y = refined(lu, system, unit, x);
            worst.refined = larger(worst.refined, backward_error(system, unit, y));
            entry = 0.0;
        }
    }
    return worst;
}

}
