#pragma once

#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/nlp/build/lowering.hpp"
#include "solver/nlp/build/records.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::nlp
{

template <typename P> struct Mapped
{
    P pattern;
    std::vector<Offset> positions;
};

struct Padded
{
    linalg::Pattern pattern;
    std::vector<Offset> added;
};

struct Multipliers
{
    std::vector<Real> rows;
    std::vector<Real> variables;
};

struct Functions
{
    std::optional<Index> objective;
    std::span<const Index> rows;
};

struct Cache
{
    std::vector<Real> x;
    std::vector<Real> out;
    bool valid = false;
};

std::vector<Real> starts_of(const Model &model, Family family);
std::vector<Real> multiplier_starts_of(const Model &model, Family family);

class Problem final : public ipm::Problem
{
  public:
    Problem(const Model &model,
            Evaluation &evaluation,
            const Lookup &lookup,
            const mpcc::Lift &lift);

    Real sense() const noexcept;
    Functions functions() const noexcept;
    bool smooth(std::span<const Real> x);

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
    std::vector<ipm::Extent> extents(const ipm::Bounds &box) const override;
    bool linear() const override;
    bool affine() const override;
    std::span<const ipm::Conic> cones() const override;

  private:
    Problem(const Model &model,
            Evaluation &evaluation,
            const Lookup &lookup,
            const mpcc::Lift &lift,
            Lowered lowered);

    void refresh(std::span<const Real> x, evaluation::Outputs outputs);
    std::span<const Real> values_at(std::span<const Real> x);
    std::span<const Real> jacobian_at(std::span<const Real> x);

    const Model &model_;
    Evaluation &evaluation_;
    Lookup lookup_;
    std::size_t inputs_;
    std::optional<Index> objective_;
    Real sense_;
    std::vector<Index> functions_;
    bool affine_;
    Records variables_;
    Records rows_;
    Multipliers multipliers_;
    std::vector<mpcc::Unit> units_;
    Mapped<linalg::Columns> jacobian_;
    Padded hessian_;
    Cache values_;
    Cache derivatives_;
    std::vector<Real> weights_;
    std::vector<ipm::Conic> cones_;
};

}
