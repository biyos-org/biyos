#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/convergence/complements.hpp"
#include "core/stopping/stopping.hpp"
#include "linalg/sparse/columns.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "solver/mpcc/lift.hpp"

#include <span>
#include <vector>

namespace biyos::solver::mpcc
{

struct Banded
{
    Complement record;
    Band own;
};

struct Jacobian
{
    const linalg::Columns &pattern;
    std::span<const Real> values;
};

class Measure
{
  public:
    Measure(const Model &model, Evaluation &evaluation, const Lookup &lookup, const Lift &lift);

    void place(std::span<const Real> x);
    void take_from(std::span<Real> residual,
                   std::span<const Real> rows,
                   const Jacobian &jacobian) noexcept;
    bool release(Real threshold) noexcept;
    void hand_over(std::span<const stopping::Entry> bounds,
                   std::span<Real> multipliers) const noexcept;

    Prefix prefix() const noexcept;
    std::span<const stopping::Entry> entries() const noexcept;
    std::span<const stopping::Entry> sides() const noexcept;
    std::span<const Real> multipliers() const noexcept;
    std::span<const stopping::Corners> corners() const noexcept;

  private:
    void weigh(const Jacobian &jacobian) noexcept;
    void shift(std::span<Real> residual, const Jacobian &jacobian) const noexcept;
    Real weight_of(const Holder &holder) const noexcept;
    Real row_weight(Index row) const noexcept;
    std::size_t slot_of(Index row) const noexcept;
    std::size_t slot_of(const Holder &holder) const noexcept;
    Holder holder_of(std::size_t side) const noexcept;
    stopping::Duals weighed(const Link &link, stopping::Duals duals) const noexcept;

    Evaluation &evaluation_;
    Lookup lookup_;
    Tolerances tolerances_;
    Prefix prefix_;
    std::vector<Banded> records_;
    std::vector<Link> links_;
    std::vector<Index> unfixed_;
    std::vector<Real> weights_;
    std::vector<Real> moves_;
    bool released_ = false;
    std::vector<Real> values_;
    std::vector<stopping::Case> cases_;
    std::vector<stopping::Entry> entries_;
    std::vector<stopping::Entry> sides_;
    std::vector<Real> multipliers_;
    std::vector<stopping::Corners> corners_;
};

}
