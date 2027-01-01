#pragma once

#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::search
{

class Boxed final : public ipm::Problem
{
  public:
    Boxed(ipm::Problem &problem, ipm::Bounds box);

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
    bool reweight(const ipm::Standing &at, std::span<const Real> x) override;
    void follow(const ipm::Bounds &box) noexcept override;
    std::vector<ipm::Extent> extents(const ipm::Bounds &box) const override;
    std::optional<Real> restoration_scale(std::span<const Real> x) const override;
    bool linear() const override;
    bool affine() const override;

  private:
    ipm::Problem &problem_;
    ipm::Bounds box_;
};

}
