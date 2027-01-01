#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

struct Function
{
    std::vector<Real> linear;
    std::vector<Real> quadratic;
};

struct Bound
{
    Real lower = 0.0;
    Real upper = 0.0;
    Band own = {};
};

struct Side
{
    std::vector<Real> lower;
    std::vector<Real> upper;
    std::vector<Band> own;

    void add(const Bound &bound);
    ipm::Bounds bounds() const;
};

struct Row
{
    Function function;
    Bound bound;
};

enum class Structure
{
    Dense,
    Diagonal,
};

class Quadratic : public ipm::Problem
{
  public:
    Quadratic(Function objective,
              std::span<const Bound> variables,
              std::span<const Row> rows,
              Structure structure = Structure::Dense);

    ipm::Shape shape() const override;
    ipm::Bounds variable_bounds() const override;
    ipm::Bounds row_bounds() const override;
    ipm::MultiplierStarts multiplier_starts() const override;
    void set_multipliers(std::vector<Real> rows, std::vector<Real> variables = {});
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
    bool affine() const override;

  private:
    Index size_;
    Function objective_;
    std::vector<Function> functions_;
    Side variables_;
    Side rows_;
    std::vector<Real> multipliers_;
    std::vector<Real> bound_multipliers_;
    linalg::Columns jacobian_;
    linalg::Pattern hessian_;
    std::vector<Real> work_;
};

}
