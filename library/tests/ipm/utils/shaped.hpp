#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <optional>
#include <span>
#include <vector>

namespace biyos::test
{

class Shaped final : public ipm::Problem
{
  public:
    ipm::Shape shape() const override { return size; }
    ipm::Bounds variable_bounds() const override { return {lower, upper, own}; }
    ipm::Bounds row_bounds() const override { return {row_lower, row_upper, row_own}; }
    ipm::MultiplierStarts multiplier_starts() const override
    {
        return {.rows = multipliers, .variables = bound_multipliers};
    }
    const linalg::Columns &jacobian_pattern() const override { return columns; }
    const linalg::Pattern &hessian_pattern() const override { return triangle; }
    Real objective(std::span<const Real>) override { return 0.0; }
    void gradient(std::span<const Real>, std::span<Real> g) override
    {
        std::ranges::fill(g, steepness);
    }
    void rows(std::span<const Real>, std::span<Real>) override {}
    Real trial(std::span<const Real>, std::span<Real> values) override
    {
        std::ranges::fill(values, trial_row);
        return trial_value;
    }
    void jacobian(std::span<const Real>, std::span<Real>) override {}
    void hessian(std::span<const Real> x, Real, std::span<const Real>, std::span<Real>) override
    {
        seen.assign(x.begin(), x.end());
    }
    bool weighted() const override { return active; }
    bool reweight(const ipm::Standing &facts, std::span<const Real> x) override
    {
        slopes.assign(facts.slopes.begin(), facts.slopes.end());
        standing = facts;
        standing.slopes = slopes;
        seen.assign(x.begin(), x.end());
        return reweighted;
    }
    void follow(const ipm::Bounds &box) noexcept override { held = box; }
    std::vector<ipm::Extent> extents(const ipm::Bounds &) const override { return edges; }
    std::optional<Real> restoration_scale(std::span<const Real>) const override { return scale; }
    std::span<const ipm::Conic> cones() const override { return conics; }

    ipm::Shape size{.variables = 1, .rows = 1};
    std::vector<Real> lower{0.0};
    std::vector<Real> upper{1.0};
    std::vector<Band> own{Band{}};
    std::vector<Real> row_lower{0.0};
    std::vector<Real> row_upper{1.0};
    std::vector<Band> row_own{Band{}};
    std::vector<Real> multipliers;
    std::vector<Real> bound_multipliers;
    linalg::Columns columns{1, {0, 1}, {0}};
    linalg::Pattern triangle{1, {0, 1}, {0}};
    std::vector<Real> seen;
    std::vector<Real> slopes;
    ipm::Standing standing;
    ipm::Bounds held;
    std::vector<ipm::Extent> edges;
    Real steepness = 0.0;
    Real trial_row = 0.0;
    Real trial_value = 0.0;
    bool active = false;
    bool reweighted = false;
    std::optional<Real> scale;
    std::vector<ipm::Conic> conics;
};

}
