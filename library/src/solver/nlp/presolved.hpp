#pragma once

#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "solver/nlp/build/problem.hpp"

#include <span>
#include <vector>

namespace biyos::solver::nlp
{

class Presolved final : public ipm::Problem
{
  public:
    Presolved(ipm::Problem &problem,
              const presolve::Reduction &reduction,
              const presolve::Engine &engine);

    ipm::Shape shape() const override;
    ipm::Bounds variable_bounds() const override;
    ipm::Bounds row_bounds() const override;
    ipm::MultiplierStarts multiplier_starts() const override;
    const linalg::Columns &jacobian_pattern() const override;
    const linalg::Pattern &hessian_pattern() const override;

    Real objective(std::span<const Real> x) override;
    void gradient(std::span<const Real> x, std::span<Real> g) override;
    void rows(std::span<const Real> x, std::span<Real> values) override;
    Real trial(std::span<const Real> x, std::span<Real> values) override;
    void jacobian(std::span<const Real> x, std::span<Real> values) override;
    void hessian(std::span<const Real> x,
                 Real weight,
                 std::span<const Real> weights,
                 std::span<Real> values) override;
    bool weighted() const override;
    bool reweight(const ipm::Standing &standing, std::span<const Real> x) override;
    void follow(const ipm::Bounds &box) noexcept override;
    std::vector<ipm::Extent> extents(const ipm::Bounds &box) const override;
    bool linear() const override;
    bool affine() const override;
    std::span<const ipm::Conic> cones() const override;

    ipm::Shape original() const;
    void scatter(std::span<const Real> kept, std::span<Real> rows) const noexcept;

  private:
    ipm::Problem &problem_;
    const presolve::Reduction &reduction_;
    const presolve::Engine &engine_;
    std::vector<Index> kept_;
    Records variables_;
    Records rows_;
    Multipliers multipliers_;
    Mapped<linalg::Columns> jacobian_;
    std::vector<Real> values_;
    std::vector<Real> entries_;
    std::vector<Real> weights_;
    std::vector<Real> slopes_;
    std::vector<Real> removed_;
};

}
