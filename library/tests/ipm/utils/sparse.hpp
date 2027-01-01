#pragma once

#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "quadratic.hpp"

#include <memory>
#include <span>
#include <vector>

namespace biyos::test
{

constexpr Index kTall = 200;

struct Column
{
    Real cost = 0.0;
    Bound bound;
    std::vector<Index> rows;
    std::vector<Real> values;
};

class Sparse final : public ipm::Problem
{
  public:
    Sparse(std::span<const Column> columns, std::span<const Bound> rows);

    ipm::Shape shape() const override;
    ipm::Bounds variable_bounds() const override;
    ipm::Bounds row_bounds() const override;
    ipm::MultiplierStarts multiplier_starts() const override;
    const linalg::Columns &jacobian_pattern() const override;
    const linalg::Pattern &hessian_pattern() const override;

    Real objective(std::span<const Real> x) override;
    void gradient(std::span<const Real> x, std::span<Real> g) override;
    void rows(std::span<const Real> x, std::span<Real> values) override;
    void jacobian(std::span<const Real> x, std::span<Real> values) override;
    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real> weights,
                 std::span<Real> values) override;
    bool linear() const override;

  private:
    std::vector<Real> costs_;
    std::vector<Real> values_;
    Side variables_;
    Side rows_;
    linalg::Columns jacobian_;
    linalg::Pattern hessian_;
};

std::unique_ptr<Sparse> identity(Index height);
std::unique_ptr<Sparse> covered(Index height, Index diagonal);

}
